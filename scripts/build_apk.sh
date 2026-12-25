#!/data/data/com.termux/files/usr/bin/bash
# Construction complète et reproductible de l'APK AETHERIA — sans Gradle ni Android Studio.
# Usage : scripts/build_apk.sh [versionName] [versionCode]
#   ex. : scripts/build_apk.sh 0.5.0 5   -> releases/Aetheria-v0.5.0.apk
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

VERSION="${1:-0.5.0}"
VERSION_CODE="${2:-5}"
PREFIX="${PREFIX:-/data/data/com.termux/files/usr}"
AJAR="$ROOT/.toolchain/android-sdk/platforms/android-35/android.jar"
OUT="$ROOT/build/apk"
LIBDIR="$OUT/lib"
OBJDIR="$OUT/obj"
DIST="$ROOT/releases"
KEYSTORE="$ROOT/android/aetheria.keystore"
KS_PASS="aetheria"
KS_ALIAS="aetheria"
TARGET="aarch64-unknown-linux-android24"

log() { printf '\033[1;36m[build]\033[0m %s\n' "$*"; }
die() { printf '\033[1;31m[erreur]\033[0m %s\n' "$*" >&2; exit 1; }

# ----------------------------------------------------------------------------
# 1. Vérifications des outils et dépendances
# ----------------------------------------------------------------------------
for tool in clang++ aapt2 apksigner java keytool python3 llvm-readelf; do
  command -v "$tool" >/dev/null 2>&1 || die "outil manquant : $tool (lancez tools/fetch_deps.sh ou pkg install ...)"
done
[ -f "$AJAR" ] || die "android.jar absent : lancez tools/fetch_deps.sh"
[ -f "$PREFIX/lib/libc++_shared.so" ] || die "libc++_shared.so absent : pkg install -y libc++"
[ -f "$ROOT/android/AndroidManifest.xml" ] || die "manifest absent"
if [ ! -f "$ROOT/android/res/mipmap-xxxhdpi/ic_launcher.png" ]; then
  log "Génération de l'icône procédurale"
  python3 tools/make_icon.py android/res/mipmap-xxxhdpi/ic_launcher.png
fi

rm -rf "$OUT"
mkdir -p "$OUT/res" "$OUT/gen" "$OBJDIR" "$LIBDIR" "$DIST"

log "AETHERIA v$VERSION (versionCode $VERSION_CODE) — cible $TARGET"

# ----------------------------------------------------------------------------
# 2. Ressources (aapt2) — aucune classe Java, hasCode=false
# ----------------------------------------------------------------------------
log "Compilation des ressources (aapt2 compile)"
aapt2 compile --dir android/res -o "$OUT/res.zip"

log "Édition des liens des ressources (aapt2 link)"
aapt2 link \
  -o "$OUT/base.apk" \
  -I "$AJAR" \
  --manifest android/AndroidManifest.xml \
  -R "$OUT/res.zip" \
  --min-sdk-version 24 \
  --target-sdk-version 35 \
  --version-code "$VERSION_CODE" \
  --version-name "$VERSION" \
  --replace-version \
  --auto-add-overlay

# ----------------------------------------------------------------------------
# 3. Compilation C++ (NativeActivity + moteur + jeu)
# ----------------------------------------------------------------------------
log "Compilation C++ (arm64-v8a, API 24, C++23)"
CXXFLAGS=(
  "--target=$TARGET" -std=c++23 -O2 -fPIC -fvisibility=hidden -g0
  -ffunction-sections -fdata-sections
  -Isrc -I"$PREFIX/include"
  "-DAETHERIA_GAME_VERSION=\"$VERSION\""
)
SRCS=()
for f in src/audio/*.cpp src/core/*.cpp src/gfx/*.cpp src/game/*.cpp; do SRCS+=("$f"); done
SRCS+=(android/android_entry.cpp)

PIDS=()
OBJS=()
i=0
for src in "${SRCS[@]}"; do
  base="$(echo "$src" | sed 's#/#_#g; s#\.cpp$##')"
  obj="$OBJDIR/$base.o"
  OBJS+=("$obj")
  logfile="$OUT/cc_$base.log"
  (
    clang++ "${CXXFLAGS[@]}" -c "$src" -o "$obj" >"$logfile" 2>&1
  ) &
  PIDS+=($!)
  i=$((i + 1))
  # limite de concurrence à 4 (3,6 Go de RAM sur l'appareil)
  if [ "${#PIDS[@]}" -ge 4 ]; then
    wait "${PIDS[0]}" || { cat "$logfile" >&2; die "échec de compilation : $src"; }
    PIDS=("${PIDS[@]:1}")
  fi
done
fail=0
for pid in "${PIDS[@]}"; do wait "$pid" || fail=1; done
if [ "$fail" -ne 0 ]; then
  for lf in "$OUT"/cc_*.log; do
    if [ -s "$lf" ] && grep -q "error:" "$lf"; then echo "--- $lf"; cat "$lf"; fi
  done
  die "échec de compilation C++"
fi
warn_count=$(cat "$OUT"/cc_*.log 2>/dev/null | grep -c "warning:" || true)
log "Compilation C++ terminée ($warn_count avertissement(s))"

# ----------------------------------------------------------------------------
# 4. Édition des liens de libmain.so (pages 16 Ko, aucune dépendance externe hors système)
# ----------------------------------------------------------------------------
log "Édition des liens de libmain.so"
clang++ "--target=$TARGET" -shared -o "$LIBDIR/libmain.so" "${OBJS[@]}" \
  -Wl,-soname,libmain.so \
  -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384 \
  -Wl,-z,relro -Wl,-z,now \
  -Wl,--gc-sections -Wl,-O1 \
  -L/system/lib64 -lGLESv2 -lEGL -landroid -llog -lOpenSLES -lm -ldl

cp "$PREFIX/lib/libc++_shared.so" "$LIBDIR/libc++_shared.so"
chmod 755 "$LIBDIR/libmain.so" "$LIBDIR/libc++_shared.so"

# Contrôle ELF : alignement 16 Ko des segments LOAD
LOAD_ALIGNS="$(llvm-readelf -lW "$LIBDIR/libmain.so" | awk '$1=="LOAD"{print $NF}' | sort -u | tr '\n' ' ')"
echo "$LOAD_ALIGNS" | grep -q "0x4000" || die "segments LOAD non alignés 16 Ko : $LOAD_ALIGNS"
log "ELF libmain.so : LOAD alignés 16 Ko ($LOAD_ALIGNS)"

# ----------------------------------------------------------------------------
# 5. Empaquetage / alignement ZIP (sans zipalign) puis signature
# ----------------------------------------------------------------------------
log "Empaquetage et alignement de l'APK (tools/pack_apk.py)"
python3 tools/pack_apk.py "$OUT/base.apk" "$OUT/unsigned.apk" "$LIBDIR"

if [ ! -f "$KEYSTORE" ]; then
  log "Création du keystore de développement (android/aetheria.keystore)"
  keytool -genkeypair -keystore "$KEYSTORE" -storepass "$KS_PASS" -keypass "$KS_PASS" \
    -alias "$KS_ALIAS" -keyalg RSA -keysize 2048 -validity 10000 \
    -dname "CN=Aetheria Dev, OU=Build, O=Aetheria, L=Termux, C=FR" >/dev/null 2>&1 \
    || die "échec de création du keystore"
fi

APK_NAME="Aetheria-v$VERSION.apk"
APK="$DIST/$APK_NAME"
log "Signature de l'APK (apksigner, schémas v1+v2+v3)"
apksigner sign \
  --ks "$KEYSTORE" --ks-key-alias "$KS_ALIAS" \
  --ks-pass "pass:$KS_PASS" --key-pass "pass:$KS_PASS" \
  --v1-signing-enabled true --v2-signing-enabled true --v3-signing-enabled true \
  --v4-signing-enabled false \
  --out "$APK" "$OUT/unsigned.apk"

# ----------------------------------------------------------------------------
# 6. Vérifications finales
# ----------------------------------------------------------------------------
log "Vérifications de l'APK signé"
apksigner verify --verbose --print-certs "$APK" > "$OUT/apksigner_verify.txt" 2>&1 \
  || { cat "$OUT/apksigner_verify.txt"; die "signature invalide"; }
grep -E "Verifies|Verified using v[123] scheme|Signer.*certificate SHA-256" "$OUT/apksigner_verify.txt" | sed 's/^/  /'
# Contrôle de la signature JAR (v1) avec minSdk 21 : apksigner ne la vérifie pas au-dessus de 24 quand v2/v3 sont valides.
apksigner verify --verbose --min-sdk-version 21 "$APK" > "$OUT/apksigner_verify_v1.txt" 2>&1 || { cat "$OUT/apksigner_verify_v1.txt"; die "signature v1 invalide"; }
grep -E "Verified using v1 scheme" "$OUT/apksigner_verify_v1.txt" | sed 's/^/  /'
python3 tools/pack_apk.py --verify-only "$APK" > "$OUT/pack_verify.txt" || { cat "$OUT/pack_verify.txt"; die "alignement ZIP invalide"; }
grep -E "\.so|resources\.arsc" "$OUT/pack_verify.txt" | sed 's/^/  /'

aapt2 dump badging "$APK" > "$OUT/badging.txt"
grep -E "^package:|^minSdkVersion:|^targetSdkVersion:|^native-code:|^launchable-activity:|^application-label:" "$OUT/badging.txt" | sed 's/^/  /'
grep -q "^package: name='com.aetheria.echoes' versionCode='$VERSION_CODE' versionName='$VERSION' " "$OUT/badging.txt" \
  || die "métadonnées de version incorrectes dans l'APK (attendu $VERSION / $VERSION_CODE)"
grep -q "NativeActivity" "$OUT/badging.txt" || die "activité lançable incorrecte"
# hasCode=false se vérifie dans le manifeste binaire (aapt2 dump xmltree)
aapt2 dump xmltree --file AndroidManifest.xml "$APK" > "$OUT/manifest_tree.txt"
grep -q "hasCode.*=false" "$OUT/manifest_tree.txt" || die "hasCode doit être false dans le manifeste binaire"
grep -q "extractNativeLibs.*=false" "$OUT/manifest_tree.txt" || die "extractNativeLibs doit être false"
if grep -q "classes.dex" "$OUT/pack_verify.txt"; then die "DEX inattendu dans l'APK"; fi
echo "  manifeste : hasCode=false, extractNativeLibs=false, aucun DEX"

BAD_NEEDED="$(llvm-readelf -d "$LIBDIR/libmain.so" | grep NEEDED | grep -vE 'lib(c|m|dl|log|android|GLESv2|EGL|OpenSLES|c\+\+_shared)\.so' || true)"
[ -z "$BAD_NEEDED" ] || die "dépendances inattendues dans libmain.so : $BAD_NEEDED"

if command -v sha256sum >/dev/null 2>&1; then
  SHA="$(sha256sum "$APK" | awk '{print $1}')"
else
  SHA="$(python3 - "$APK" <<'PY'
import hashlib,sys
print(hashlib.sha256(open(sys.argv[1],'rb').read()).hexdigest())
PY
)"
fi
SIZE="$(stat -c %s "$APK" 2>/dev/null || wc -c < "$APK")"
log "APK prêt : $APK"
log "  taille : $SIZE octets | sha256 : $SHA"
log "  installation : adb install -r \"$APK\"  (ou copie manuelle sur l'appareil puis ouvrir le fichier)"

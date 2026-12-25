#!/data/data/com.termux/files/usr/bin/bash
# Récupère les dépendances de build manquantes (android.jar). Idempotent.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TC="$ROOT/.toolchain"
AJAR="$TC/android-sdk/platforms/android-35/android.jar"
if [ ! -f "$AJAR" ]; then
  echo "[deps] android.jar absent → téléchargement platform-35_r02.zip (64 Mo)"
  mkdir -p "$TC/downloads" "$TC/android-sdk/platforms"
  curl -fL --retry 3 -o "$TC/downloads/platform-35_r02.zip" https://dl.google.com/android/repository/platform-35_r02.zip
  unzip -o -q "$TC/downloads/platform-35_r02.zip" android-35/android.jar -d "$TC/android-sdk/platforms/"
fi
echo "[deps] android.jar: $AJAR"
for tool in clang++ aapt2 apksigner java keytool python3; do
  if ! command -v "$tool" >/dev/null 2>&1; then
    echo "[deps] OUTIL MANQUANT: $tool — installez avec: pkg install -y clang aapt2 apksigner openjdk-21 android-tools python" >&2
    exit 1
  fi
done
if [ ! -f "${PREFIX:-/data/data/com.termux/files/usr}/lib/libc++_shared.so" ]; then
  echo "[deps] libc++_shared.so introuvable — installez libc++ (pkg install -y libc++)" >&2; exit 1
fi
echo "[deps] OK"

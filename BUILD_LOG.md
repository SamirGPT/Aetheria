# Journal de build — AETHERIA (nom de travail)

## Session principale
- **Début de session** : 2026-12-25T16:14:18+01:00 (date -Is)
- **Hôte** : Termux natif Android 15, aarch64, 8 cœurs, 3,6 Go RAM, 38 Go libres
- **Clang** : 21.1.8, cible par défaut `aarch64-unknown-linux-android24`
- **NDK sysroot** : `ndk-sysroot 30` (Termux), en-têtes Android de base présents
- **Outils installés pendant la session** :
  - `pkg install -y aapt2 apksigner openjdk-21 android-tools` → aapt2 2.20-android-16.0.0_r4, apksigner 0.9, OpenJDK 21.0.13.1, adb 37.0.1
  - `pkg install -y mesa-dev` → en-têtes GLES3/EGL (et Mesa hôte pour tests hors écran)
- **Manquants au départ** : aapt2, zipalign, apksigner, java, android.jar, glue NativeActivity, en-têtes GLES3/EGL.
- **Décisions de contournement** :
  - `android.jar` : téléchargé depuis `platform-35_r02.zip` (dépôt officiel Google).
  - `zipalign` : absent des dépôts Termux aarch64 → outil Python local `tools/zipalign.py` (alignement des entrées non compressées sur 4096 octets,page-alignement des .so).
  - Glue `android_native_app_glue` : source AOSP ajoutée dans `third_party/` (ou glue minimal maison).
  - Backend graphique : **OpenGL ES 3.0 + EGL** (choix à confirmer après test de compilation).

## Journal chronologique
- 16:14 — Vérification de l'environnement, installation des paquets, initialisation du dépôt Git.

# Journal de build — AETHERIA — Sève & Échos

## Résumé de livraison

- **Jeu** : AETHERIA — Sève & Échos, jeu original de survie/construction voxel pour Android arm64-v8a (API 24+), package `com.aetheria.echoes`, mécanique originale **Tissage d'Écho** (balises liées → dôme protecteur + Élan).
- **APK final** : `releases/Aetheria-v0.5.0.apk` — `2 008 091` octets, SHA-256 `e6580aff9335dd648dfe4a3156ac68663f04e7b37ced95ee9190c983cd281f4b` (signé v1+v2+v3, aligné 16 Ko, `hasCode=false`, aucun DEX).
- **Commande exacte de build** :
  ```bash
  cd ~/voxel-engine && tools/fetch_deps.sh && scripts/build_apk.sh 0.5.0 5
  ```
  (sortie : `releases/Aetheria-v0.5.0.apk` ; `versionName=0.5.0`, `versionCode=5`).
- **Installation** : `adb install -r ~/voxel-engine/releases/Aetheria-v0.5.0.apk`, ou copier l'APK sur l'appareil (stockage interne) puis l'ouvrir pour l'installer (autoriser les sources inconnues).
- **Validation** : harnais hôte 240/240 vérifications réussies (5 exécutions consécutives vertes, graines aléatoires), 20 captures 960×540 inspectées ; validation statique complète de l'APK (signature, alignement, manifeste binaire, badging, ELF).
- **Limite principale** : aucun appareil Android n'était joignable (pas d'adb connecté, pas de root, `termux-am` sans socket) → l'APK **n'a pas été lancé sur un téléphone réel** ; il est validé statiquement et par un harnais hors écran qui exécute les mêmes sources C++ (hors glue Android).

## Session

- **Début de session** : 2026-12-25T16:14:18+01:00.
- **Fin de session** : 2026-12-25T18:26:52+01:00 (durée totale : 2 h 12 min).
- **Hôte** : Termux natif Android 15, aarch64, 8 cœurs, 3,6 Go de RAM, 38 Go libres, UID `u0_a360` non root.
- **Outils** : `clang++` 21.1.8 (cible `aarch64-unknown-linux-android24`), `aapt2` 2.20-android-16.0.0_r4, `apksigner` 0.9, OpenJDK 21.0.13.1, `keytool`, `adb` 37.0.1, `python3` (bibliothèque standard uniquement), `llvm-readelf`, `unzip`. **`zipalign` absent** des dépôts Termux aarch64. **Gradle et Android Studio non utilisés.**
- **Paquets installés pendant la session** : `aapt2`, `apksigner`, `openjdk-21`, `android-tools`, `mesa-dev`, `mesa` (Mesa sert au rendu hôte hors écran llvmpipe ; `libc++` et `ndk-sysroot 30` déjà présents).
- **Dépendance téléchargée** : `android.jar` API 35 (archive officielle Google `platform-35_r02.zip`), extrait dans `.toolchain/android-sdk/platforms/android-35/android.jar` par `tools/fetch_deps.sh`.

## Décisions d'architecture et contournements

| Sujet | Décision |
|---|---|
| Interface Android | `android.app.NativeActivity` en C++ pur, `android:hasCode="false"`, aucune classe Java, aucun DEX ; glue maison `android/android_entry.cpp` (pas de `android_native_app_glue` AOSP, pas de `third_party/`). |
| Threads | Thread principal Android : callbacks de cycle de vie ; thread de rendu : EGL/GLES 3.0 + `Game::frame()` ; thread d'entrée : `AInputQueue_attachLooper` → file `Input` protégée par mutex. |
| Rendu | OpenGL ES 3.0 + EGL (Vulkan 1.1+ non nécessaire) : shaders ciel, monde atlas éclairé, cubes entités/objets tenus, lignes (câbles, dômes, sélection), batch UI 2D. |
| Entrées | Tactile virtuel (joystick, regard par glissement, boutons Casser/Poser/Sauter/Descendre/Tisser-Élan, HUD Sac/Pause, barre rapide), clavier/souris relative, manette. |
| Audio | OpenSL ES (AAudio est API 26, incompatible minSdk 24) + synthèse procédurale 100 % code (20 sons). |
| Assets | Aucun asset externe : atlas terrain 256×256 (8×8 tuiles 32 px, 34 `TILE_*`), atlas objets/icônes 256×256, police vectorielle maison 8×10 (ASCII + accents/ligatures français + °•…—’«»), icône d'application procédurale (`tools/make_icon.py`, déterministe). |
| Sauvegarde | Format binaire little-endian + CRC32 maison (`src/core/save.cpp`), fichier `internalDataPath/aetheria_save.bin`, sauvegarde auto 45 s + pause + bouton + `onBackground()`. |
| APK | `aapt2 compile/link` + `clang++` + `pack_apk.py` + `apksigner`. `zipalign` absent → `tools/pack_apk.py` réécrit le ZIP de façon déterministe : `.so` et `resources.arsc` stockés, `.so` alignés 16 384 octets, `resources.arsc` aligné 4 octets, entrées triées, horodatage fixe 2009-01-01, `eattr` Unix bruts, contrôle CRC ; `--verify-only` revérifie alignement/CRC/absence de DEX. |
| Pages 16 Ko | `-Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384` : segments `LOAD` de `libmain.so` alignés `0x4000` ; `libc++_shared.so` de Termux (aligné `0x4000`) empaqueté dans `lib/arm64-v8a/`. |
| Keystore | Keystore de développement `android/aetheria.keystore` (alias/mot de passe `aetheria`), créé automatiquement par le script s'il est absent. |
| Libellés | Cible `aarch64-unknown-linux-android24`, `minSdk 24`, `targetSdk 35`, `android:extractNativeLibs="false"`, liaison `-L/system/lib64 -lGLESv2 -lEGL -landroid -llog -lOpenSLES -lm -ldl` ; clang ajoute automatiquement `libc++_shared.so` et un `RUNPATH` Termux inoffensif (voir limites). |
| Harnais hôte | Mêmes sources compilées avec `-DAETHERIA_HOST`, EGL Mesa hors écran (`EGL_PLATFORM_SURFACELESS_MESA`, pbuffer), ES3 llvmpipe, captures PPM converties en PNG par `tools/ppm2png.py` (stdlib). Options `--shots`, `--no-shots`, `--size`, `--tmp`, env `AETHERIA_SIZE`, `AETHERIA_RD`, `AETHERIA_TIMING`, `AETHERIA_FULL_RENDER` ; hooks `setRenderEnabledForTest`/`renderNowForTest` pour différer le rendu. |
| Mécanique originale | **Tissage d'Écho** : balises (max 2 liens, portée 28) ; réseau lié = dôme rayon 8 (régénération santé + Sève +6/s, anti-froid, anti-spawn hostile, ralentissement/brûlure des hostiles) + **Élan** (téléportation vers une autre balise du réseau, 15 Sève, recharge 8 s). |
| Progression | 18 recettes ; pas d'objets outils : paliers `pickTier/swordTier/armorTier` 0..3 améliorés par recettes (Pierre → Fer → Aether, Établi requis) ; recettes avancées avec Établi à proximité ; craft par livre de recettes tactile + onglet Créatif (palette, vol, craft gratuit). |
| Contenus | 6 biomes (Océan, Plaines d'Émeraude, Forêt d'Ambre, Désert de Cuivre, Pics de Givre, Terres de Braise), grottes 3D, minerais, arbres/buissons/champignons-lunes/cactus, 4 créatures (Trotteur, Lumibiche, Rôdeur d'Ombre, Volanciel) avec IA et butins distincts, survie santé/faim/Sève/froid lunaire/abri/gel/famine. |
| Jalons | Code cumulatif écrit en une seule session : les 5 APK de jalon partagent les mêmes sources ; seuls `versionName`/`versionCode` diffèrent (1..5). C'est indiqué ci-dessous sans réécrire l'historique. |

## Journal chronologique

Heures locales (UTC+1), issues des horodatages des journaux et des fichiers.

- **16:14** — Vérification de l'environnement (aarch64, 8 cœurs, 3,6 Go, UID non root, ni adb connecté ni `su`), installation de `aapt2 apksigner openjdk-21 android-tools`, `mesa-dev`, `mesa`. Constat : `zipalign` absent.
- **16:15–16:18** — Téléchargement de `android.jar` API 35, test de link `.so` Android (segments `LOAD` à `0x4000`), initialisation Git, premier commit `40fc74b chore: initialiser le dépôt et le journal de build`, rédaction de ce journal.
- **16:18–17:20** — Écriture de tous les modules C++ : `core` (math, bruit, blocs, objets, inventaire/recettes, monde, génération, maillage, sauvegarde, physiques, entités/IA, entrées), `gfx` (textures procédurales, police vectorielle, renderer GLES3), `audio` (mixeur + OpenSL ES), `game` (`game.cpp`, `ui.cpp`), `host` (harnais), `android/android_entry.cpp`, `AndroidManifest.xml`, ressources, icône procédurale, `tools/ppm2png.py`, `tools/pack_apk.py`, `scripts/build_apk.sh`.
- **17:20–17:28** — Compilation hôte complète et premières corrections : `KEY_F3` dupliqué retiré, include `audio_device.hpp` manquant, fonction `R()` locale dans `ui.cpp`, variables inutilisées, report de `f.keyDown` dans `input.cpp`, garde `AETHERIA_HOST` dans `audio_device.cpp`, désérialisation `save.cpp` corrigée (lecture séquentielle depuis la position 0, vérification de la position finale et du CRC, message « somme de contrôle CRC invalide »), `recipeCraftable` (artisanat créatif testé avant l'Établi), enum warning `game.cpp`, macro `GAME_VERSION` surchargeable, hooks de test rendu.
- **17:28–17:35** — Débogage du harnais : chargement des 49 chunks, sauvegarde/CRC/recettes/monde, puis scénarios E2E. Premier run complet : 220 OK / 12 FAIL.
- **17:30** — Premières captures : **la police n'affichait rien** (atlas vide). Cause : `rasterizeCell` ajoutait les coordonnées absolues de la cellule (`cx`, `cy`) à des segments déjà locaux → aucun pixel ne touchait les traits. Correction : évaluation en coordonnées locales (0..8, 0..10). Vérifié par l'atlas (3 718 pixels d'encre) puis par toutes les captures (textes et accents français lisibles).
- **17:35–17:42** — Correction des 12 échecs du harnais (tous des défauts de scénario : plateau de marche dégagé, balayage de yaw pour la pose, délai de 0,35 s après tissage, tolérances, corruption testée après retour au menu, recherche du Rôdeur par position). **Deux vrais bugs de jeu corrigés au passage** :
  1. `World::echoActionNear` renvoyait `SurgeReady` dès qu'une balise avait un lien, empêchant d'accepter un 2e lien (chaînage) ; il propose désormais `WeaveReady` tant que la balise a moins de 2 liens et qu'une cible libre existe à portée.
  2. La famine ne s'appliquait pas sous un dôme (branche `else` de la protection) ; les dégâts de famine s'appliquent maintenant partout.
  Résultat : 233 OK / 0 FAIL en ~20–25 s.
- **17:42–17:47** — Première exécution de `scripts/build_apk.sh 0.5.0 5` : compilation C++ 0 avertissement, `libmain.so` lié (LOAD `0x4000`), APK empaqueté/aligné/signé. Trois défauts de script corrigés : `aapt2 link` ignorait `--version-code/--version-name` sans `--replace-version` (badging resté en 0.1.0/1) ; la vérification v1 de `apksigner` est ignorée quand v2/v3 sont valides (ajout d'un contrôle `--min-sdk-version 21` montrant v1=true) ; motif de contrôle du badging trop strict. Suppression des fichiers `.idsig` (`--v4-signing-enabled false`).
- **17:48–17:54** — Nettoyage des avertissements restants (renderer, ui, textures, harnais → 0 avertissement hôte et Android). Première passe des 4 autres APK de jalon (0.1.0 à 0.4.0).
- **17:49–17:54** — Revue de code `@kimi-architect` lancée en parallèle (voir « Échecs et incidents notables »).
- **17:54–18:08** — Ajout de tests d'intégrité des assets procéduraux : ils révèlent que **l'icône du Champignon-Lune (cellule 33 de l'atlas objets) n'était pas dessinée** → ajout d'un dessin dédié (chapeau violet, pied pâle, points lumineux). Le test vérifie maintenant chaque tuile du terrain, chaque icône d'objet/interface et 43 glyphes clés (ASCII, accents, ponctuation, symboles).
- **18:00–18:08** — Robustesse des scénarios E2E face aux graines aléatoires (le monde est tiré au sort à chaque nouvelle partie) : arène plate 5×5 hors dôme pour les combats (le Trotteur blessé fuit, le Rôdeur doit poursuivre), téléportation du joueur sur l'objet pour tester le ramassage automatique, remise à zéro des entités avant les mesures de dégâts de gel (un Volanciel de spawn nocturne faussait la comparaison d'armure). **5 exécutions consécutives vertes (240 OK / 0 FAIL)**.
- **18:09–18:14** — Première reconstruction des 5 APK de jalon avec toutes les corrections : 0.1.0, 0.2.0 et 0.3.0 terminés ; build interrompu accidentellement par l'utilisateur pendant 0.4.0, processus nettoyés et APK partiels effacés.
- **18:16–18:17** — Auto-revue de la glue Android (et relecture de `save.cpp`) : correction d'une course potentielle sur `ANativeWindow` (référence conservée par `onNativeWindowCreated`/`onNativeWindowDestroyed`, acquise sous verrou par le thread de rendu avant usage) ; compilation Android de `android_entry.cpp` vérifiée sans avertissement. Dernier passage du harnais hôte après ces changements : **240 OK / 0 FAIL** (21,7 s) et 20 captures régénérées. Revue ciblée `@kimi-architect` relancée sur `android_entry.cpp` + `save.cpp`.
- **18:18–18:24** — Reconstruction finale des 5 APK de jalon (0.5.0 à 18:19:59, 0.1.0 à 18:21:03, 0.2.0 à 18:22:05, 0.3.0 à 18:23:05, 0.4.0 à 18:24:06), 0 avertissement sur les 6 journaux de compilation, contrôles statiques complets sur les 5 APK.
- **18:24–18:25** — Test de reproductibilité : rebuild de 0.5.0 (18:24:38 → 18:25:39) → SHA-256 identique. Vérification des 5 APK (signature v1+v2+v3, alignement, badging, manifeste, ELF).
- **18:26** — Commits et tags annotés `v0.1.0` → `v0.5.0` (chacun sur le commit ajoutant son APK signé/aligné dans `releases/`).
- **2026-12-25T18:26:52+01:00** — Fin de session, rapport final.

## Échecs et incidents notables

- **Revues `@kimi-architect` sans réponse** : trois tentatives. (1) Session `ses_d52375872ffeIOUykHlaIaqWhU` : `Timed out waiting for response headers`. (2) Session `ses_d51e5adaaffe3MFvTe3Kh0nUas` (revue finale) : également expirée (`Timed out waiting for response headers`). (3) Session ciblée `ses_d51cbc96bffeecPs7Ou12lZKGh` sur `android_entry.cpp` + `save.cpp` relancée à 18:16 : également expirée (`Timed out waiting for response headers`). Revue manuelle équivalente effectuée à la place : lecture complète de la glue (fenêtre acquise/libérée par référence comptée, file d'entrée mutexée, jointures des threads, pas de course ni d'interblocage détectés ; seule correction appliquée : conservation d'une référence `ANativeWindow` dans `onNativeWindowCreated`/`onNativeWindowDestroyed`) et de `save.cpp` (lecture bornée, CRC vérifié avant désérialisation, fin de fichier stricte, nombre d'éditions/balises/liens plafonné, aucune allocation non bornée) : aucun constat bloquant.
- **Police illisible** (atlas vide) : bug de repère dans `rasterizeCell`, détecté uniquement par l'inspection visuelle des captures ; corrigé et couvert par un test de glyphes.
- **Icône Champignon-Lune manquante** : détectée par le test d'intégrité des atlas, ajoutée.
- **Chaînage du Tissage bloqué** et **famine neutralisée par le dôme** : bugs de logique trouvés par les scénarios E2E, corrigés.
- **Faux échecs du harnais** : dus au relief/à la graine aléatoire et à des temps d'attente trop courts, pas au jeu ; scénarios rendus déterministes (plateaux/arène, temporisations).
- **`zipalign` indisponible** : remplacé par `tools/pack_apk.py` (écriture ZIP avec alignement 16 Ko vérifié).
- **`/tmp` non inscriptible** : répertoires temporaires placés sous `build/hosttmp` et `.toolchain/tmp`.

## Jalons, tags Git et APK

Tous les APK sont construits avec la même base de code finale (session unique) ; chaque jalon se distingue par sa version et l'APK correspondant. Chaque APK a passé les contrôles automatiques du script : `apksigner verify` (v1+v2+v3), `pack_apk.py --verify-only` (alignement 16 Ko des `.so`, 4 octets pour `resources.arsc`, CRC, aucun DEX), `aapt2 dump badging` (package, versions, `minSdk 24`, `targetSdk 35`, `NativeActivity`), manifeste binaire (`hasCode=false`, `extractNativeLibs=false`), dépendances ELF autorisées uniquement.

| Jalon | Tag annoté | Contenu | APK | Heure du build | Taille (octets) | SHA-256 |
|---|---|---|---|---|---|---|
| v0.5.0 | `v0.5.0` | Tissage d'Écho (dôme + Élan), mode créatif, finitions, stabilité, corrections de la revue | `releases/Aetheria-v0.5.0.apk` | 18:19:59 | 2 008 091 | `e6580aff9335dd648dfe4a3156ac68663f04e7b37ced95ee9190c983cd281f4b` |
| v0.4.0 | `v0.4.0` | Ressources, inventaire, artisanat (18 recettes), équipement par paliers, créatures et IA | `releases/Aetheria-v0.4.0.apk` | 18:24:06 | 2 008 090 | `ce95f658be6c25cf42fef97671f2d269d6f101061a92ae439143496e50cd8192` |
| v0.3.0 | `v0.3.0` | Cycle jour/nuit, lumière, audio OpenSL ES, sauvegarde/chargement binaire testée | `releases/Aetheria-v0.3.0.apk` | 18:23:05 | 2 008 091 | `86a37f1649b58d6ed421ba7c83b2dd6be64d1a58e8dc1f91697c4638ea44be18` |
| v0.2.0 | `v0.2.0` | Chunks, génération procédurale, biomes, collisions, destruction/pose de blocs | `releases/Aetheria-v0.2.0.apk` | 18:22:05 | 2 008 092 | `06f398e2dbf00413aa1c9dac933d91c3c97f73a60cf6886aeed8fcf0e86127e9` |
| v0.1.0 | `v0.1.0` | Squelette APK + NativeActivity + moteur voxel + vue 1re personne + HUD/FPS + build reproductible | `releases/Aetheria-v0.1.0.apk` | 18:21:03 | 2 008 092 | `b23812946566e2edeb1841b547b6150ff577f5f481d06ac9a425a62c0acdd4b1` |

Détail des jalons :
- **v0.1.0** : squelette APK + NativeActivity + moteur voxel + vue première personne + HUD/FPS + build reproductible.
- **v0.2.0** : chunks, génération procédurale, biomes, collisions, destruction/pose de blocs.
- **v0.3.0** : cycle jour/nuit, lumière, audio OpenSL ES, sauvegarde/chargement binaire testée.
- **v0.4.0** : ressources, inventaire, artisanat (18 recettes), équipement par paliers, créatures et IA.
- **v0.5.0** : Tissage d'Écho (dôme + Élan), mode créatif, finitions, stabilité, corrections de la revue.

## Tests et vérifications

### Harnais hôte (mêmes sources que l'APK, EGL Mesa llvmpipe, 960×540)

Commande :
```bash
rm -rf build/hosttmp build/shots && mkdir -p build/hosttmp build/shots
./build/aetheria_host --tmp build/hosttmp --shots build/shots
python3 tools/ppm2png.py build/shots build/shots
```
Dernier résultat : **240 réussis, 0 échoués** en 21,7 s (5 exécutions consécutives vertes avec des graines différentes, puis une dernière exécution verte après la correction `ANativeWindow`, 21,7 s).

Répartition : logique sauvegarde/CRC/recettes/monde/assets 42 OK · rendu hors écran 1 · titre 7 · chargement/nouvelle partie 14 · déplacement/saut/souris 8 · casser/ramasser/poser 11 · inventaire/artisanat/équipement 29 · pause/créatif/palette/vol 20 · Tissage/dôme/Élan 31 · survie/froid/gel/famine/mort/réapparition 19 · créatures/combat/butin 9 · sauvegarde/chargement UI/corruption 37 · tactile 11 · clôture (aucune erreur GL) 1.

Points couverts notables :
- sauvegarde binaire : aller-retour complet, fichier disque, octet altéré, fichier tronqué, CRC détecté, chemin invalide ;
- 18 recettes, Établi requis, 9 améliorations, visibilité des paliers, craft créatif gratuit ;
- monde : déterminisme par graine, 6 biomes présents, éditions export/import, raycast DDA ;
- E2E : titre → nouvelle partie → chargement → déplacement/sprint/saut → casser/ramasser/poser → inventaire/onglets/craft/améliorations → pause/créatif/vol/palette → Tissage (A–B, chaînage A–C, saturation, retrait), dôme (régénération, anti-froid, brûlure du Rôdeur), Élan (téléportation, coût 15 Sève, recharge) → froid/abri/gel/armure/mort/réapparition/famine/manger → créatures (présence, combat épée Aether, butin, Rôdeur qui poursuit et blesse) → sauvegarde via UI, retour titre, Continuer, vérification champ par champ, `onBackground()`, corruption refusée → tactile (joystick 1,20 bloc, regard −0,72 rad, saut, boutons, pause) → aucune erreur GL.

Captures (20, 960×540, PPM → PNG) inspectées visuellement : `01_title`, `02_loading`, `03_playing_day`, `04_debug_overlay`, `05_inventory_bag`, `06_craft_table`, `07_craft_upgrades`, `08_echo_tab`, `09_pause`, `10_creative_palette`, `11_echo_weave_hint`, `12_dome_night`, `13_elan_arrival`, `14_night_outside`, `15_dead`, `16_creatures_day`, `17_pause_saved`, `18_title_with_save`, `19_loaded_game`, `20_touch_controls` (fichiers dans `build/shots/`, non suivis par Git ; régénérables par la commande ci-dessus).

### Validation statique de l'APK

- `apksigner verify --verbose` : `Verifies`, v2=true, v3=true ; `--min-sdk-version 21` : v1=true ; certificat SHA-256 `182d42077c58ffbb2aa654f36d0aef64d72c5cdecd025dda1b42ef51d438f514` (keystore de développement).
- `tools/pack_apk.py --verify-only` : `lib/arm64-v8a/libc++_shared.so` et `lib/arm64-v8a/libmain.so` stockés (méthode 0), offsets 16384 et 1441792, alignement 16384 OK ; `resources.arsc` stocké, aligné 4 ; 5 entrées + META-INF, aucun DEX.
- `aapt2 dump badging` : `package name='com.aetheria.echoes'`, `minSdkVersion 24`, `targetSdkVersion 35`, `native-code: arm64-v8a`, `launchable-activity: android.app.NativeActivity`, label « AETHERIA — Sève & Échos ».
- `aapt2 dump xmltree` : `hasCode=false`, `extractNativeLibs=false`, `screenOrientation=sensorLandscape`.
- `llvm-readelf` : ELF64 AArch64 DYN, `SONAME libmain.so`, `NEEDED` = `libGLESv2.so libEGL.so libandroid.so liblog.so libOpenSLES.so libm.so libdl.so libc++_shared.so libc.so`, 3 segments `LOAD` alignés `0x4000`.
- Reproductibilité : rebuild de 0.5.0 le 2026-12-25 de 18:24:38 à 18:25:39 → 2 008 091 octets, SHA-256 `e6580aff9335dd648dfe4a3156ac68663f04e7b37ced95ee9190c983cd281f4b` identique au premier build de 18:19:59 (0.2.0 et 0.3.0 avaient déjà donné des empreintes identiques lors de la passe interrompue de 18:10–18:13 : `06f398e2…` et `86a37f16…`).

## Défauts connus et limites

1. **Pas de test sur appareil réel** : aucun adb/root/`termux-am` exploitable sur l'hôte. L'APK est validé statiquement et le code de jeu par le harnais hôte ; la glue Android (`android_entry.cpp`, OpenSL ES) est compilée/liée pour Android mais n'a pas été exécutée sur un téléphone. Risques résiduels : comportement EGL/OpenSL ES propre au constructeur, immersion, manette physique.
2. **`RUNPATH` Termux** : clang (Termux) inscrit `DT_RUNPATH=/data/data/com.termux/files/usr/bin/../../usr/lib` dans `libmain.so`. Ce chemin n'existe pas dans le bac à sable de l'application ; sans effet, mais non nettoyé (nettoieur ELF non implémenté).
3. **Signature** : keystore de développement (`android/aetheria.keystore`, mot de passe `aetheria`) versionné pour permettre la mise à jour des APK de test ; à remplacer par une clé de publication.
4. **Audio** : non audible dans le harnais hôte (OpenSL ES actif seulement sur Android) ; le mixeur et les 20 sons procéduraux sont testés indirectement (aucun crash, appels couverts par le code de jeu).
5. **Performance** : rendu hôte llvmpipe lent (le mode `AETHERIA_RD` diffère le rendu pour les tests) ; les performances GPU réelles sur téléphone ne sont pas mesurées.
6. **Jalons** : les 5 APK partagent le code final cumulé (session unique) ; ils ne constituent pas un historique incrémental du code.
7. **Gameplay** : la génération est limitée à 49 chunks de rayon autour du joueur ; les créatures passives ne se reproduisent pas ; les tests de froid/gel utilisent des réglages directs (setters) pour être rapides.
8. **Harnais** : dépend de Mesa/EGL et de `libGLESv2` de Termux (hôte uniquement) ; scripts de test non intégrés au build APK.

## Fichiers et commandes utiles

- `scripts/build_apk.sh <versionName> <versionCode>` — build complet APK (ressources, C++ Android, lien 16 Ko, empaquetage/alignement, signature, vérifications). Exemple : `scripts/build_apk.sh 0.5.0 5`. Sortie : `releases/Aetheria-v<version>.apk`.
- `tools/fetch_deps.sh` — vérifie les outils et télécharge `android.jar` si besoin.
- `tools/pack_apk.py` — empaquetage/alignement ZIP déterministe ; `--verify-only <apk>` pour contrôler un APK.
- `tools/ppm2png.py` — conversion des captures PPM en PNG (stdlib).
- `tools/make_icon.py` — icône procédurale déterministe (`android/res/mipmap-xxxhdpi/ic_launcher.png`).
- Compilation hôte et tests : voir `README.md` ou la section « Tests et vérifications » ci-dessus.
- `build/` (non suivi) contient les objets, le binaire hôte, les journaux de build et les captures ; `releases/` (suivi) contient les 5 APK.

## Installation de l'APK

```bash
# Avec un appareil connecté et adb :
adb install -r ~/voxel-engine/releases/Aetheria-v0.5.0.apk

# Sans adb : copier releases/Aetheria-v0.5.0.apk sur l'appareil (par exemple via le stockage
# partagé ou Termux), puis ouvrir le fichier depuis un gestionnaire de fichiers et autoriser
# l'installation de sources inconnues pour l'application concernée.
```

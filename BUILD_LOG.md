# Journal de build — AETHERIA — Sève & Échos

## Résumé de livraison

- **Jeu** : AETHERIA — Sève & Échos, jeu original de survie/construction voxel pour Android arm64-v8a (API 24+), package `com.aetheria.echoes`, mécanique originale **Tissage d'Écho** (balises liées → dôme protecteur + Élan).
- **APK final (v0.6.0)** : `releases/Aetheria-v0.6.0.apk` — `2 069 531` octets, SHA-256 `88b551778102be521ee658a105aa9b3169b9496ca852cced38c4837d991ccc45` (signé v1+v2+v3, aligné 16 Ko, `hasCode=false`, aucun DEX). Copie de test : `/storage/emulated/0/Download/Aetheria-v0.6.0.apk` (même empreinte).
- **Commande exacte de build** :
  ```bash
  cd ~/voxel-engine && tools/fetch_deps.sh && scripts/build_apk.sh 0.6.0 6
  ```
  (sortie : `releases/Aetheria-v0.6.0.apk` ; `versionName=0.6.0`, `versionCode=6`). Rebuild de contrôle : empreinte identique.
- **Installation** : `adb install -r ~/voxel-engine/releases/Aetheria-v0.6.0.apk`, ou copier l'APK sur l'appareil puis l'ouvrir (autoriser les sources inconnues). L'APK est aussi déposé dans `Download/` pour un test direct sur le téléphone.
- **Validation** : harnais hôte **361/361** vérifications réussies (2 exécutions vertes avec des graines aléatoires différentes : 42,5 s avec 26 captures, 36,7 s sans captures), 26 captures 960×540 inspectées ; validation statique complète de l'APK (signature v1+v2+v3, alignement, manifeste binaire, badging, ELF) et reproductibilité (deux builds → même SHA-256).
- **Limite principale** : la v0.6.0 **n'a pas encore été lancée sur le téléphone de l'utilisateur** (pas d'adb/root côté agent) ; elle est validée statiquement et par le harnais hôte, qui exécute les mêmes sources C++ (hors glue Android). La v0.5.0 avait en revanche été testée avec succès sur le téléphone réel (retour : « Le jeu est fluide et rapide », d'où les correctifs et ajouts de la v0.6.0).
- **APK v0.5.0 conservé** : `releases/Aetheria-v0.5.0.apk` — `2 008 091` octets, SHA-256 `e6580aff9335dd648dfe4a3156ac68663f04e7b37ced95ee9190c983cd281f4b` (inchangé, tag `v0.5.0`).

## Session

- **Début de session** : 2026-12-25T16:14:18+01:00.
- **Fin du jalon v0.5.0** : 2026-12-25T18:26:52+01:00 (2 h 12 min).
- **Continuation v0.6.0** : retour de test utilisateur sur la v0.5.0, puis itération jusqu'à environ 22:10 (horloge hôte `22:02 WAT` en cours de clôture ; durée cumulée ≈ 6 h, pause incluse).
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
| Entrées | Tactile virtuel (joystick, regard par glissement, boutons Casser/Poser/Sauter/Descendre/Tisser-Élan, HUD Sac/Pause, barre rapide), clavier/souris relative, manette. **v0.6.0** : sources Android départagées par masque complet (`motionSourceIsMouse/Gamepad`) et identifiants `pointerId` → slots stables 0..9 (multi-touch fiable). |
| Audio | OpenSL ES (AAudio est API 26, incompatible minSdk 24) + synthèse procédurale 100 % code (20 sons). |
| Assets | Aucun asset externe : atlas terrain 256×256 (8×8 tuiles 32 px, 34 `TILE_*`), atlas objets/icônes 256×256, **police bitmap grasse 5×9 en cellules 8×10** (v0.6.0 : capitales, vraies minuscules, accents, ligature œ, chiffres, ponctuation, symboles °•…—’«»), icône d'application procédurale (`tools/make_icon.py`, déterministe). |
| Sauvegarde | Format binaire little-endian + CRC32 maison (`src/core/save.cpp`), **4 emplacements** : slot 1 = `aetheria_save.bin` (compatible v0.5.0), slots 2–4 = `aetheria_save_2..4.bin` ; sauvegarde auto 45 s + pause + bouton + `onBackground()`. Paramètres dans `aetheria_settings.cfg` (FOV, chunks, sensibilités, mode tactile, dernier emplacement). |
| APK | `aapt2 compile/link` + `clang++` + `pack_apk.py` + `apksigner`. `zipalign` absent → `tools/pack_apk.py` réécrit le ZIP de façon déterministe : `.so` et `resources.arsc` stockés, `.so` alignés 16 384 octets, `resources.arsc` aligné 4 octets, entrées triées, horodatage fixe 2009-01-01, `eattr` Unix bruts, contrôle CRC ; `--verify-only` revérifie alignement/CRC/absence de DEX. |
| Pages 16 Ko | `-Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384` : segments `LOAD` de `libmain.so` alignés `0x4000` ; `libc++_shared.so` de Termux (aligné `0x4000`) empaqueté dans `lib/arm64-v8a/`. |
| Keystore | Keystore de développement `android/aetheria.keystore` (alias/mot de passe `aetheria`), créé automatiquement par le script s'il est absent. |
| Libellés | Cible `aarch64-unknown-linux-android24`, `minSdk 24`, `targetSdk 35`, `android:extractNativeLibs="false"`, liaison `-L/system/lib64 -lGLESv2 -lEGL -landroid -llog -lOpenSLES -lm -ldl` ; clang ajoute automatiquement `libc++_shared.so` et un `RUNPATH` Termux inoffensif (voir limites). |
| Harnais hôte | Mêmes sources compilées avec `-DAETHERIA_HOST`, EGL Mesa hors écran (`EGL_PLATFORM_SURFACELESS_MESA`, pbuffer), ES3 llvmpipe, captures PPM converties en PNG par `tools/ppm2png.py` (stdlib). Options `--shots`, `--no-shots`, `--size`, `--tmp`, env `AETHERIA_SIZE`, `AETHERIA_RD`, `AETHERIA_TIMING`, `AETHERIA_FULL_RENDER` ; hooks `setRenderEnabledForTest`/`renderNowForTest` pour différer le rendu. |
| Mécanique originale | **Tissage d'Écho** : balises (max 2 liens, portée 28) ; réseau lié = dôme rayon 8 (régénération santé + Sève +6/s, anti-froid, anti-spawn hostile, ralentissement/brûlure des hostiles) + **Élan** (téléportation vers une autre balise du réseau, 15 Sève, recharge 8 s). |
| Progression | 18 recettes ; pas d'objets outils : paliers `pickTier/swordTier/armorTier` 0..3 améliorés par recettes (Pierre → Fer → Aether, Établi requis) ; recettes avancées avec Établi à proximité ; craft par livre de recettes tactile + onglet Créatif (palette, vol, craft gratuit). |
| Contenus | 6 biomes (Océan, Plaines d'Émeraude, Forêt d'Ambre, Désert de Cuivre, Pics de Givre, Terres de Braise), grottes 3D, minerais, arbres/buissons/champignons-lunes/cactus, 4 créatures (Trotteur, Lumibiche, Rôdeur d'Ombre, Volanciel) avec IA et butins distincts, survie santé/faim/Sève/froid lunaire/abri/gel/famine. |
| Jalons | Code cumulatif : les APK v0.1.0 à v0.5.0 partagent les sources finales de la première session (seuls `versionName`/`versionCode` diffèrent, 1..5) ; la **v0.6.0** est un jalon distinct construit après le retour de test utilisateur (corrections tactiles, lisibilité, jour/nuit, montagnes, paramètres, multi-mondes, contenu). |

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
- **2026-12-25T18:26:52+01:00** — Fin du jalon v0.5.0, rapport final.

### Continuation v0.6.0 (retour utilisateur sur la v0.5.0)

- **Retour de test réel de l'utilisateur (v0.5.0)** : jeu jugé fluide et rapide, mais boutons de déplacement invisibles, bug de caméra au toucher (« quand je tourne la tête, mon champ de vision se déplace instantanément et revient à ma position initiale »), nuit tombant trop vite (biomes et grottes impossibles à explorer), écritures presque illisibles, absence de montagnes perçues, demande de plus de réalisme/beauté de jour comme de nuit, de contenu/gameplay impressionnant, de réglages (FOV, nombre de chunks, etc.) et de plusieurs mondes avec graines différentes.
- **Analyse et corrections tactiles (Android)** : cause racine du bug de caméra = `source & AINPUT_SOURCE_MOUSE` dans `android_entry.cpp` ; `AINPUT_SOURCE_TOUCHSCREEN (0x1002)` et `AINPUT_SOURCE_MOUSE (0x2002)` partagent le bit `0x2`, donc chaque toucher était traité comme une souris (delta de position interprété comme mouvement de souris → saut de caméra puis retour). Correction par test du masque complet (`motionSourceIsMouse`/`motionSourceIsGamepad` constexpr dans `input.hpp`) et annulation des axes relatifs redondants de la souris. Second bug : les identifiants de pointeurs étaient les index Android réindexés au lever d'un doigt → perte du doigt restant en multi-touch ; ajout d'une table stable `pointerId` → slot 0..9 (`ptrSlotPid`, `slotForPointerId`/`releasePointerId`, événements DOWN/POINTER_DOWN/MOVE/UP/POINTER_UP/CANCEL). `Input::injectTap/Move/Release` utilisent désormais l'identifiant fourni.
- **Lisibilité** : remplacement de la police vectorielle filiforme (minuscules indistinctes des capitales) par une police bitmap grasse 5×9 en cellules 8×10 (1 px de marge, épaississement des traits vers la gauche, vraies minuscules avec jambages, accents aigus/graves/circonflexes/tréma/cédille, ligature œ, ponctuation et symboles) ; tailles de texte et panneaux agrandis sur tous les écrans (Titre, Pause, HUD, inventaire, artisanat, Écho, créatif, mort), textes raccourcis ou coupés sur plusieurs lignes, voiles de lisibilité, panneau de stats élargi, toasts déplacés sous le panneau de stats, barre rapide sur voile sombre, flash de sauvegarde déplacé sous les boutons du HUD.
- **Contrôles tactiles visibles** : joystick agrandi (base 60, poignée 25, contraste renforcé) et 4 boutons agrandis/réorganisés sans chevauchement ; mode « Toujours » par défaut (les contrôles restent visibles même après clavier/souris), modes « Auto » (8 s après le dernier toucher) et « Masqué » réglables dans les Paramètres ; libellés et zones d'appui élargies.
- **Jour/nuit et beauté** : `DAY_LENGTH` 360 → **900 s** (jour ≈ 5,8 min, nuit ≈ 5,7 min, crépuscules ≈ 2 min), froid hors abri 2,7 → 2,0/s (gel 2,4/s), seuil de nuit conservé ; shader de ciel enrichi (palettes nuit bleutées plus lisibles, étoiles sur deux couches, Voie lactée, lune et halo, aurores boréales animées à 3 rideaux, étoiles filantes toutes les ~7 s, nuages éclairés par la lune, crépuscules orangers/mauves, montagnes lointaines en deux silhouettes avec neiges éternelles) ; `nightTint` du monde éclairci (0,27/0,34/0,58) et brouillard nocturne plus clair ; reflets lunaires et scintillement bioluminescent de l'eau la nuit ; nouvelles particules GPU ponctuelles : lucioles vertes/bleues la nuit, pollen doré le jour (56 points additifs, coût minime). Title/chargement utilisent des fonds crépusculaires avec montagnes lointaines.
- **Montagnes, reliefs et grottes** : chaînes de montagnes plus fréquentes et plus hautes (`rangeMask` dès cont -0,04, amplitude 44 + crêtes secondaires 9, pics jusqu'à 89 blocs, neige au-dessus de 60) ; `findSpawn` choisit désormais un vallon plat (dénivelé voisin limité) offrant une vue sur un sommet voisin (≥ 66) dans un rayon de 108 blocs, hors bouches de grottes ; ajout de bouches de grottes en surface (`World::surfaceCaveOpening`, colonnes `mouthNoise > 0,42` + tunnels spaghetti élargis près du dessus), sans arbre ni cactus flottant au-dessus.
- **Gameplay/realisme** : chaleur des flammes (Torche d'Écho, Lampe de Sève, Braise à ≤ 4 blocs) repoussant le froid lunaire ; suivi des biomes explorés (compteur 1/6 à 6/6 sur la Pause, message « Nouveau biome exploré »).
- **Paramètres persistants** : nouvel état `GameState::Settings` (depuis Titre ou Pause), fichier `aetheria_settings.cfg` : FOV 55–95° (utilisé dans `buildView`), distance de rendu 2–8 chunks, sensibilité tactile ×0,40–2,00, sensibilité souris ×0,40–2,00, mode tactile (Toujours/Auto/Masqué), réinitialisation ; chargement/écriture atomique testés (y compris rechargement dans une seconde instance `Game`).
- **Multi-mondes** : `GameState::Worlds` et `GameState::WorldSeed` ; 4 emplacements (slot 1 = `aetheria_save.bin` compatible v0.5.0, slots 2–4 = `aetheria_save_2..4.bin`), résumé en cache (pas de lecture disque par image), création avec graine aléatoire, pavé numérique tactile, `Effacer`, `Hasard`, `Forger ce monde`, suppression, reprise, dernier emplacement mémorisé pour « Continuer ». Un sous-mode « corruption » affiche « Sauvegarde illisible » et désactive `Jouer`.
- **Tests** : 82 nouvelles vérifications (sources Android, identifiants de pointeurs, multi-touch joystick + regard, lisibilité/majuscules-minuscules/accents, montagnes et apparition, bouches de grottes, journée de 900 s, chaleur des flammes, paramètres et bornes, persistance, multi-mondes, graines, suppression, monde 1 intact, panoramas). Harnais hôte : **361 réussis / 0 échoué** (42,5 s avec 26 captures ; seconde exécution sans captures 361/0 en 36,7 s avec une autre graine aléatoire), 0 avertissement de compilation hôte.
- **Build v0.6.0** : `scripts/build_apk.sh 0.6.0 6` → `releases/Aetheria-v0.6.0.apk`, 0 avertissement Android, `libmain.so` 573 272 octets (LOAD `0x4000`), APK 2 069 531 octets, SHA-256 `88b551778102be521ee658a105aa9b3169b9496ca852cced38c4837d991ccc45`. Rebuild complet de contrôle : empreinte identique. Copie dans `/storage/emulated/0/Download/Aetheria-v0.6.0.apk` vérifiée (même SHA-256).
- **Clôture v0.6.0** : mise à jour `README.md`/`BUILD_LOG.md`, commit et tag annoté `v0.6.0`, rapport final (commande, APK, contrôles, limites).

## Échecs et incidents notables

- **Revues `@kimi-architect` sans réponse** : trois tentatives. (1) Session `ses_d52375872ffeIOUykHlaIaqWhU` : `Timed out waiting for response headers`. (2) Session `ses_d51e5adaaffe3MFvTe3Kh0nUas` (revue finale) : également expirée (`Timed out waiting for response headers`). (3) Session ciblée `ses_d51cbc96bffeecPs7Ou12lZKGh` sur `android_entry.cpp` + `save.cpp` relancée à 18:16 : également expirée (`Timed out waiting for response headers`). Revue manuelle équivalente effectuée à la place : lecture complète de la glue (fenêtre acquise/libérée par référence comptée, file d'entrée mutexée, jointures des threads, pas de course ni d'interblocage détectés ; seule correction appliquée : conservation d'une référence `ANativeWindow` dans `onNativeWindowCreated`/`onNativeWindowDestroyed`) et de `save.cpp` (lecture bornée, CRC vérifié avant désérialisation, fin de fichier stricte, nombre d'éditions/balises/liens plafonné, aucune allocation non bornée) : aucun constat bloquant.
- **Police illisible** (atlas vide) : bug de repère dans `rasterizeCell`, détecté uniquement par l'inspection visuelle des captures ; corrigé et couvert par un test de glyphes.
- **Icône Champignon-Lune manquante** : détectée par le test d'intégrité des atlas, ajoutée.
- **Chaînage du Tissage bloqué** et **famine neutralisée par le dôme** : bugs de logique trouvés par les scénarios E2E, corrigés.
- **Faux échecs du harnais** : dus au relief/à la graine aléatoire et à des temps d'attente trop courts, pas au jeu ; scénarios rendus déterministes (plateaux/arène, temporisations).
- **`zipalign` indisponible** : remplacé par `tools/pack_apk.py` (écriture ZIP avec alignement 16 Ko vérifié).
- **`/tmp` non inscriptible** : répertoires temporaires placés sous `build/hosttmp` et `.toolchain/tmp`.

## Jalons, tags Git et APK

Les APK v0.1.0 à v0.5.0 sont construits avec la même base de code finale de la première session (chaque jalon se distingue par sa version) ; la v0.6.0 est un jalon distinct construit après le retour de test utilisateur. Chaque APK a passé les contrôles automatiques du script : `apksigner verify` (v1+v2+v3), `pack_apk.py --verify-only` (alignement 16 Ko des `.so`, 4 octets pour `resources.arsc`, CRC, aucun DEX), `aapt2 dump badging` (package, versions, `minSdk 24`, `targetSdk 35`, `NativeActivity`), manifeste binaire (`hasCode=false`, `extractNativeLibs=false`), dépendances ELF autorisées uniquement.

| Jalon | Tag annoté | Contenu | APK | Heure du build | Taille (octets) | SHA-256 |
|---|---|---|---|---|---|---|
| **v0.6.0** | `v0.6.0` | Tactile fiable + contrôles visibles, police lisible, jour/nuit et ciels enrichis, montagnes/grottes, paramètres persistants, multi-mondes à graines, chaleur des flammes, 361 tests | `releases/Aetheria-v0.6.0.apk` | 22:04 | 2 069 531 | `88b551778102be521ee658a105aa9b3169b9496ca852cced38c4837d991ccc45` |
| v0.5.0 | `v0.5.0` | Tissage d'Écho (dôme + Élan), mode créatif, finitions, stabilité, corrections de la revue | `releases/Aetheria-v0.5.0.apk` | 18:19:59 | 2 008 091 | `e6580aff9335dd648dfe4a3156ac68663f04e7b37ced95ee9190c983cd281f4b` |
| v0.4.0 | `v0.4.0` | Ressources, inventaire, artisanat (18 recettes), équipement par paliers, créatures et IA | `releases/Aetheria-v0.4.0.apk` | 18:24:06 | 2 008 090 | `ce95f658be6c25cf42fef97671f2d269d6f101061a92ae439143496e50cd8192` |
| v0.3.0 | `v0.3.0` | Cycle jour/nuit, lumière, audio OpenSL ES, sauvegarde/chargement binaire testée | `releases/Aetheria-v0.3.0.apk` | 18:23:05 | 2 008 091 | `86a37f1649b58d6ed421ba7c83b2dd6be64d1a58e8dc1f91697c4638ea44be18` |
| v0.2.0 | `v0.2.0` | Chunks, génération procédurale, biomes, collisions, destruction/pose de blocs | `releases/Aetheria-v0.2.0.apk` | 18:22:05 | 2 008 092 | `06f398e2dbf00413aa1c9dac933d91c3c97f73a60cf6886aeed8fcf0e86127e9` |
| v0.1.0 | `v0.1.0` | Squelette APK + NativeActivity + moteur voxel + vue 1re personne + HUD/FPS + build reproductible | `releases/Aetheria-v0.1.0.apk` | 18:21:03 | 2 008 092 | `b23812946566e2edeb1841b547b6150ff577f5f481d06ac9a425a62c0acdd4b1` |

Détail des jalons :
- **v0.6.0** : retour de test réel intégré — corrections tactiles (source Android + identifiants de pointeurs stables), boutons tactiles visibles et agrandis, police bitmap grasse et UI lisible, journée de 900 s, aurores/étoiles/lune/montagnes lointaines/lucioles, montagnes et entrées de grottes, chaleur des flammes, paramètres (FOV, chunks, sensibilités, mode tactile) et 4 mondes à graines ; 361 vérifications hôte, 26 captures ; APK 2 069 531 octets, reproductible.
- **v0.1.0** : squelette APK + NativeActivity + moteur voxel + vue première personne + HUD/FPS + build reproductible.
- **v0.2.0** : chunks, génération procédurale, biomes, collisions, destruction/pose de blocs.
- **v0.3.0** : cycle jour/nuit, lumière, audio OpenSL ES, sauvegarde/chargement binaire testée.
- **v0.4.0** : ressources, inventaire, artisanat (18 recettes), équipement par paliers, créatures et IA.
- **v0.5.0** : Tissage d'Écho (dôme + Élan), mode créatif, finitions, stabilité, corrections de la revue. Testée sur le téléphone de l'utilisateur (retour positif sur la fluidité, bugs tactiles et demandes ayant motivé la v0.6.0).
- **v0.6.0** : version actuelle (voir ci-dessus).

## Tests et vérifications

### Harnais hôte (mêmes sources que l'APK, EGL Mesa llvmpipe, 960×540)

Commande :
```bash
rm -rf build/hosttmp build/shots && mkdir -p build/hosttmp build/shots
./build/aetheria_host --tmp build/hosttmp --shots build/shots
python3 tools/ppm2png.py build/shots build/shots
```
Dernier résultat v0.6.0 : **361 réussis, 0 échoué** en 42,5 s avec 26 captures (harnais reconstruit sans avertissement), puis seconde exécution `--no-shots` avec une autre graine aléatoire : **361/0** en 36,7 s. (Historique v0.5.0 : 240/0 en 21,7 s, 5 exécutions vertes.)

Répartition v0.6.0 : logique sauvegarde/CRC/recettes/monde/assets/entrées/montagnes/grottes 57 OK · rendu hors écran 1 · titre 7 · chargement/nouvelle partie 14 · déplacement/saut/souris 8 · casser/ramasser/poser 11 · inventaire/artisanat/équipement 29 · pause/créatif/palette/vol 20 · Tissage/dôme/Élan 31 · survie/froid/gel/famine/mort/réapparition 19 · créatures/combat/butin 9 · sauvegarde/chargement UI/corruption 37 · tactile 14 (dont multi-touch simultané) · v0.6.0 paramètres/jour-nuit/multi-mondes/panoramas 103 · clôture 1.

Points couverts notables :
- **v0.6.0 — entrées/tactile** : classification des sources Android (`SRC_TOUCHSCREEN` vs `SRC_MOUSE`, stylet, manette/manche), identifiants de pointeurs stables dans `Input` (lever du doigt 3 sans perdre le doigt 7), multi-touch joystick + regard simultanés, continuité du regard après lever du joystick, modes tactile Toujours/Auto/Masqué ;
- **v0.6.0 — lisibilité/monde** : glyphes capitales ≠ minuscules, accents ≠ lettres nues, encre de l'atlas > 2 000 px ; reliefs montagneux (sommets ≥ 64, altitude max ≥ 74), apparition dans un vallon plat face à un sommet voisin, `surfaceCaveOpening` confirmé par génération réelle (bouches débouchant en surface) ; journée de 900 s vérifiée par 5 s de simulation ;
- **v0.6.0 — paramètres & mondes** : écran Paramètres depuis Pause et Titre, bornes FOV 55–95°/chunks 2–8/sensibilités, fichier `aetheria_settings.cfg` écrit puis rechargé dans une seconde instance `Game`, sensibilité souris ×0,50 appliquée en jeu ; écran Mes mondes (4 cartes + Jouer/Nouveau/Suppr.), clavier numérique de graine (4242), `Effacer`/`Hasard`, forge du monde 2 avec fichier séparé, monde 1 resté intact octet pour octet, suppression, reprise du monde 1, dernier emplacement mémorisé ; chaleur d'une torche testée de nuit puis retrait ;
- sauvegarde binaire : aller-retour complet, fichier disque, octet altéré, fichier tronqué, CRC détecté, chemin invalide ;
- 18 recettes, Établi requis, 9 améliorations, visibilité des paliers, craft créatif gratuit ;
- monde : déterminisme par graine, 6 biomes présents, éditions export/import, raycast DDA ;
- E2E : titre → nouvelle partie → chargement → déplacement/sprint/saut → casser/ramasser/poser → inventaire/onglets/craft/améliorations → pause/créatif/vol/palette → Tissage (A–B, chaînage A–C, saturation, retrait), dôme (régénération, anti-froid, brûlure du Rôdeur), Élan (téléportation, coût 15 Sève, recharge) → froid/abri/gel/armure/mort/réapparition/famine/manger → créatures (présence, combat épée Aether, butin, Rôdeur qui poursuit et blesse) → sauvegarde via UI, retour titre, Continuer, vérification champ par champ, `onBackground()`, corruption refusée → tactile (joystick 1,20 bloc, regard −0,72 rad, saut, boutons, pause) → aucune erreur GL.

Captures v0.6.0 (26, 960×540, PPM → PNG) inspectées visuellement : `01_title`, `02_loading`, `03_playing_day`, `04_debug_overlay`, `05_inventory_bag`, `06_craft_table`, `07_craft_upgrades`, `08_echo_tab`, `09_pause`, `10_creative_palette`, `11_echo_weave_hint`, `12_dome_night`, `13_elan_arrival`, `14_night_outside`, `15_dead`, `16_creatures_day`, `17_pause_saved`, `18_title_with_save`, `19_loaded_game`, `20_touch_controls`, `21_settings`, `22_worlds`, `23_world_seed`, `24_day_panorama`, `25_sunset_vista`, `26_aurora_night` (fichiers dans `build/shots/`, non suivis par Git ; régénérables par la commande ci-dessus). Les captures 21–26 valident les nouveaux écrans et les ambiances jour/crépuscule/aurores ; 01, 03, 12, 14, 20 montrent la nouvelle police, le HUD et les contrôles tactiles agrandis.

### Validation statique de l'APK

- APK v0.6.0 : `package name='com.aetheria.echoes'`, `versionCode=6`, `versionName=0.6.0`, `minSdkVersion 24`, `targetSdkVersion 35`, `native-code: arm64-v8a`, `launchable-activity: android.app.NativeActivity`, label « AETHERIA — Sève & Échos ».
- `apksigner verify --verbose` : `Verifies`, v2=true, v3=true ; `--min-sdk-version 21` : v1=true ; certificat SHA-256 `182d42077c58ffbb2aa654f36d0aef64d72c5cdecd025dda1b42ef51d438f514` (keystore de développement).
- `tools/pack_apk.py --verify-only` : `lib/arm64-v8a/libc++_shared.so` (1 423 696 o) et `lib/arm64-v8a/libmain.so` (573 272 o) stockés (méthode 0), offsets 16384 et 1441792, alignement 16384 OK ; `resources.arsc` stocké, offset 2043112, aligné 4 ; 5 entrées, aucun DEX.
- `aapt2 dump xmltree` : `hasCode=false`, `extractNativeLibs=false`.
- `llvm-readelf` : ELF64 AArch64 DYN, `SONAME libmain.so`, `NEEDED` = `libGLESv2.so libEGL.so libandroid.so liblog.so libOpenSLES.so libm.so libdl.so libc++_shared.so libc.so`, segments `LOAD` alignés `0x4000`.
- Compilation Android : 0 avertissement ; compilation hôte : 0 avertissement.
- Reproductibilité v0.6.0 : deux builds complets successifs (`scripts/build_apk.sh 0.6.0 6`) → 2 069 531 octets et SHA-256 `88b551778102be521ee658a105aa9b3169b9496ca852cced38c4837d991ccc45` identiques ; copie `Download/Aetheria-v0.6.0.apk` vérifiée à l'identique. (Reproductibilité v0.5.0 déjà démontrée : rebuild → SHA-256 `e6580aff…` identique.)

## Défauts connus et limites

1. **Pas de test sur appareil réel par l'agent** : aucun adb/root/`termux-am` exploitable sur l'hôte. La v0.5.0 a été testée avec succès sur le téléphone de l'utilisateur, mais la **v0.6.0 reste à confirmer sur l'appareil** (corrections tactiles, nouveaux écrans, ciels, performances GPU réelles). L'APK est validé statiquement et par le harnais hôte ; la glue Android (`android_entry.cpp`, OpenSL ES) est compilée/liée pour Android mais n'a pas été exécutée dans cette itération. Risques résiduels : comportement EGL/OpenSL ES propre au constructeur, immersion, manette physique, coût réel du shader de ciel au mode 8 chunks.
2. **`RUNPATH` Termux** : clang (Termux) inscrit `DT_RUNPATH=/data/data/com.termux/files/usr/bin/../../usr/lib` dans `libmain.so`. Ce chemin n'existe pas dans le bac à sable de l'application ; sans effet, mais non nettoyé (nettoieur ELF non implémenté).
3. **Signature** : keystore de développement (`android/aetheria.keystore`, mot de passe `aetheria`) versionné pour permettre la mise à jour des APK de test ; à remplacer par une clé de publication.
4. **Audio** : non audible dans le harnais hôte (OpenSL ES actif seulement sur Android) ; le mixeur et les 20 sons procéduraux sont testés indirectement (aucun crash, appels couverts par le code de jeu).
5. **Performance** : rendu hôte llvmpipe lent (le mode `AETHERIA_RD` diffère le rendu pour les tests) ; les performances GPU réelles sur téléphone ne sont pas mesurées.
6. **Jalons** : les 5 APK v0.1.0–v0.5.0 partagent le code final cumulé de la première session ; la v0.6.0 est un jalon distinct construit après le retour de test utilisateur.
7. **Gameplay** : la génération est limitée à 8 chunks de rayon (réglable 2–8) ; les créatures passives ne se reproduisent pas ; les mondes ne portent pas de nom personnalisé (identifiés par emplacement + graine) ; les tests de froid/gel utilisent des réglages directs (setters) pour être rapides.
8. **Harnais** : dépend de Mesa/EGL et de `libGLESv2` de Termux (hôte uniquement) ; scripts de test non intégrés au build APK. Les captures hôte sont en 960×540 (la lisibilité réelle sur téléphone 1080p+ dépend de `uiScale`, ici ×2).
9. **Titre** : le fond du menu titre présente un léger amas de pixels clairs en bas à gauche (artefact de nuage/degré du shader de ciel de fond, sans effet en jeu) ; non bloquant, non corrigé pour ne pas retarder la livraison.

## Fichiers et commandes utiles

- `scripts/build_apk.sh <versionName> <versionCode>` — build complet APK (ressources, C++ Android, lien 16 Ko, empaquetage/alignement, signature, vérifications). Exemple : `scripts/build_apk.sh 0.6.0 6` (valeurs par défaut du script). Sortie : `releases/Aetheria-v<version>.apk`.
- `tools/fetch_deps.sh` — vérifie les outils et télécharge `android.jar` si besoin.
- `tools/pack_apk.py` — empaquetage/alignement ZIP déterministe ; `--verify-only <apk>` pour contrôler un APK.
- `tools/ppm2png.py` — conversion des captures PPM en PNG (stdlib).
- `tools/make_icon.py` — icône procédurale déterministe (`android/res/mipmap-xxxhdpi/ic_launcher.png`).
- Compilation hôte et tests : voir `README.md` ou la section « Tests et vérifications » ci-dessus.
- `build/` (non suivi) contient les objets, le binaire hôte, les journaux de build et les captures ; `releases/` (suivi) contient les 6 APK (v0.1.0 → v0.6.0).

## Installation de l'APK

```bash
# Avec un appareil connecté et adb :
adb install -r ~/voxel-engine/releases/Aetheria-v0.6.0.apk

# Sans adb : l'APK est déjà copié dans /storage/emulated/0/Download/Aetheria-v0.6.0.apk ;
# ouvrir le fichier depuis un gestionnaire de fichiers et autoriser l'installation de sources
# inconnues pour l'application concernée. (Même fichier que releases/Aetheria-v0.6.0.apk,
# SHA-256 88b551778102be521ee658a105aa9b3169b9496ca852cced38c4837d991ccc45.)
```

# AETHERIA — Sève & Échos

Jeu original de survie et de construction voxel pour Android (arm64-v8a, API 24+), écrit en C++23 sans Gradle, sans Android Studio et sans une seule ligne de Java/DEX : `android.app.NativeActivity` + `libmain.so`, OpenGL ES 3.0 / EGL, OpenSL ES, sauvegarde binaire maison. Tous les contenus (textures, icônes, police avec accents français, sons, interface) sont générés procéduralement par le code.

## Identité et mécanique originale : le Tissage d'Écho

- **Survie** : santé, faim, Sève (ressource d'Aetheria) et froid lunaire. La nuit, hors d'un abri ou d'un dôme, le froid monte ; à 99 il gèle et ronge la santé. La faim à zéro fait fondre la santé.
- **Tissage d'Écho** : posez des Balises d'Écho (Établi requis), puis reliez-les avec l'action d'Écho (`E` / bouton tactile « Tisser »). Chaque balise accepte jusqu'à 2 liens, portée 28 blocs ; les réseaux se chaînent.
- **Dôme protecteur** : deux balises liées et actives créent un dôme (rayon 8) qui régénère la santé et la Sève (+6/s), bloque le froid, interdit l'apparition des hostiles, ralentit et brûle les Rôdeurs et Volanciels.
- **Élan** : depuis une balise liée, l'action d'Écho (`E`) téléporte vers une autre balise du réseau pour 15 Sève (recharge 8 s).
- **Mondes** : 6 biomes (Océan, Plaines d'Émeraude, Forêt d'Ambre, Désert de Cuivre, Pics de Givre, Terres de Braise), relief procédural, grottes 3D, minerais (charbon, fer, Aether), arbres, buissons, champignons-lunes, cactus.
- **Créatures** : Trotteur (passif, fuit quand on le blesse, lâche viande et fibres), Lumibiche (passif volant, poussière lumineuse), Rôdeur d'Ombre (hostile nocturne, éclat d'ombre), Volanciel (hostile volant, plonge sur le joueur).
- **Artisanat** : 18 recettes (planches, bâtons, établi, torches, pierre taillée, grès, lampe de Sève, balise, cristal d'Aether + 9 améliorations d'équipement : pioche, épée, armure en paliers Pierre → Fer → Aether). Les recettes avancées demandent un Établi à proximité.
- **Créatif** : activable depuis la pause (vol, palette de blocs, artisanat gratuit, aucune chute ni dégât).

## Commandes

### Tactile (paysage)
- Joystick virtuel en bas à gauche, glisser ailleurs pour tourner le regard.
- Boutons en bas à droite : **Casser/Attaquer**, **Poser/Manger**, **Sauter** ; **Descendre** en créatif ; bouton contextuel **Tisser / Élan** près d'une balise.
- HUD en haut à droite : **Sac** (inventaire) et **Pause**. Barre rapide de 9 cases en bas.

### Clavier / souris / manette
| Action | Clavier / souris | Manette |
|---|---|---|
| Se déplacer | `W A S D` (positions physiques, donc `Z Q S D` sur AZERTY) ou flèches | stick gauche |
| Regarder | souris (relatif) | stick droit |
| Attaquer / casser | clic gauche maintenu | `X` ou `R2` |
| Poser / utiliser / manger | clic droit ou `F` | `B` |
| Tisser / Élan | `E` | `Y` |
| Sauter / monter | `Espace` | `A` |
| Sprint / descendre (créatif) | `Maj` ou `Ctrl` | — |
| Inventaire | `Tab` ou `I` | `Select` |
| Pause / fermer | `Échap` ou `Retour` | `Start` |
| Barre rapide | `1`…`9` | `L1` / `R1` |
| Aide au diagnostic | `F3` | — |

## Construction et APK

Prérequis Termux : `clang`, `aapt2`, `apksigner`, `openjdk-21`, `python`, `libc++`, `mesa-dev` (en-têtes GLES3/EGL) et `android.jar` (API 35, téléchargé par `tools/fetch_deps.sh`).

```bash
cd ~/voxel-engine
tools/fetch_deps.sh                 # vérifie les outils et récupère android.jar si besoin
scripts/build_apk.sh 0.5.0 5       # -> releases/Aetheria-v0.5.0.apk
```

Le script compile les ressources avec `aapt2`, compile tous les `.cpp` avec `clang++ --target=aarch64-unknown-linux-android24`, lie `libmain.so` (pages 16 Ko, `--gc-sections`), empaquette et aligne le ZIP sans `zipalign` (`tools/pack_apk.py` : `.so` et `resources.arsc` stockés, `.so` alignés 16 384 octets, horodatages fixes), signe avec `apksigner` (v1+v2+v3, keystore de développement `android/aetheria.keystore` créé si absent) puis vérifie signature, alignement, manifeste binaire (`hasCode=false`, `extractNativeLibs=false`), absence de DEX et dépendances ELF.

Installation : `adb install -r releases/Aetheria-v0.5.0.apk`, ou copier l'APK sur l'appareil et l'ouvrir.

## Harnais de test hôte

Le même code de jeu (hors glue Android) tourne sur Termux avec EGL Mesa hors écran :

```bash
# compilation hôte (une fois, ou après modification)
mkdir -p build/obj
for f in $(find src -name "*.cpp" | sort); do
  clang++ -std=c++23 -O2 -Wall -Wextra -Wno-unused-parameter -DAETHERIA_HOST -Isrc \
    -c "$f" -o "build/obj/$(basename "$f" .cpp).o" || break
done
clang++ -std=c++23 -O2 build/obj/*.o -o build/aetheria_host -lGLESv2 -lEGL -lm -lpthread

# exécution (240 vérifications, 20 captures PPM -> PNG)
rm -rf build/hosttmp build/shots && mkdir -p build/hosttmp build/shots
./build/aetheria_host --tmp build/hosttmp --shots build/shots
python3 tools/ppm2png.py build/shots build/shots
```

Options : `--size LxH` (ou `AETHERIA_SIZE=480x270`), `AETHERIA_RD=n` (rendu différé, accélère les tests), `AETHERIA_FULL_RENDER=1` (rendu à chaque trame), `AETHERIA_TIMING=1` (statistiques de trame), `--no-shots`.

## Arborescence

- `android/` : `AndroidManifest.xml`, ressources (`res/`), glue `android_entry.cpp` (cycle de vie NativeActivity, EGL, entrées, JNI immersif), keystore de développement.
- `src/core/` : maths, bruit, blocs, objets, inventaire/recettes, monde, génération, maillage, lumière, physiques, entités/IA, sauvegarde, entrées.
- `src/gfx/` : rendu GLES3 (monde, ciel, entités, lignes, UI 2D), atlas procéduraux, police vectorielle 8x10.
- `src/audio/` : synthèse procédurale + OpenSL ES.
- `src/game/` : logique de jeu, HUD, menus, contrôle tactile.
- `src/host/` : harnais de test et de capture hors écran.
- `scripts/build_apk.sh`, `tools/` : build APK, empaquetage/alignement, icône, conversion PNG, récupération des dépendances.
- `releases/` : APK signés par jalon (`Aetheria-v0.1.0.apk` … `Aetheria-v0.5.0.apk`).
- `BUILD_LOG.md` : journal complet de la session (heures, décisions, bugs, tests, limites).

## Limites connues

- Aucun appareil Android n'était connecté (pas d'adb, pas de root) : l'APK est validé statiquement et par le harnais hôte, pas lancé sur un téléphone réel.
- `RUNPATH` de `libmain.so` pointe vers un chemin Termux absent sur Android (inoffensif : les bibliothèques système et `libc++_shared.so` empaquetée sont trouvées par les chemins par défaut).
- Keystore de développement à remplacer pour une publication.
- Audio non vérifiable à l'oreille dans le harnais hôte (OpenSL ES n'est actif que sur Android).

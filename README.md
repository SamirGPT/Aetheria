# AETHERIA — Sève & Échos

Jeu original de survie et de construction voxel pour Android (arm64-v8a, API 24+), écrit en C++23 sans Gradle, sans Android Studio et sans une seule ligne de Java/DEX : `android.app.NativeActivity` + `libmain.so`, OpenGL ES 3.0 / EGL, OpenSL ES, sauvegarde binaire maison. Tous les contenus (textures, icônes, police avec accents français, sons, interface, ciel) sont générés procéduralement par le code.

Version actuelle : **0.6.0** (`releases/Aetheria-v0.6.0.apk`, versionCode 6).

## Identité et mécanique originale : le Tissage d'Écho

- **Survie** : santé, faim, Sève (ressource d'Aetheria) et froid lunaire. La nuit, hors d'un abri, d'un dôme ou d'une flamme proche, le froid monte ; à 99 il gèle et ronge la santé. La faim à zéro fait fondre la santé. La journée complète dure 15 minutes (900 s) : jour, crépuscule, nuit lunaire.
- **Chaleur des flammes** : une Torche d'Écho, une Lampe de Sève ou une poche de braise à moins de 4 blocs repousse le froid lunaire et réchauffe (en plus des abris et des dômes).
- **Tissage d'Écho** : posez des Balises d'Écho (Établi requis), puis reliez-les avec l'action d'Écho (`E` / bouton tactile « Tisser »). Chaque balise accepte jusqu'à 2 liens, portée 28 blocs ; les réseaux se chaînent.
- **Dôme protecteur** : deux balises liées et actives créent un dôme (rayon 8) qui régénère la santé et la Sève (+6/s), bloque le froid, interdit l'apparition des hostiles, ralentit et brûle les Rôdeurs et Volanciels.
- **Élan** : depuis une balise liée, l'action d'Écho (`E`) téléporte vers une autre balise du réseau pour 15 Sève (recharge 8 s).
- **Mondes** : 4 emplacements de sauvegarde indépendants (graines différentes, saisie tactile ou tirage au hasard), 6 biomes (Océan, Plaines d'Émeraude, Forêt d'Ambre, Désert de Cuivre, Pics de Givre, Terres de Braise), chaînes de montagnes neigeuses, entrées de grottes en surface, grottes 3D, minerais (charbon, fer, Aether), arbres, buissons, champignons-lunes, cactus. L'apparition est choisie dans un vallon plat offrant une vue sur les montagnes.
- **Découverte** : les biomes explorés sont suivis (compteur sur l'écran Pause, message lors d'un nouveau biome).
- **Créatures** : Trotteur (passif, fuit quand on le blesse, lâche viande et fibres), Lumibiche (passif volant, poussière lumineuse), Rôdeur d'Ombre (hostile nocturne, éclat d'ombre), Volanciel (hostile volant, plonge sur le joueur).
- **Artisanat** : 18 recettes (planches, bâtons, établi, torches, pierre taillée, grès, lampe de Sève, balise, cristal d'Aether + 9 améliorations d'équipement : pioche, épée, armure en paliers Pierre → Fer → Aether). Les recettes avancées demandent un Établi à proximité.
- **Créatif** : activable depuis la pause (vol, palette de blocs, artisanat gratuit, aucune chute ni dégât).

## Nouveautés v0.6.0

- **Tactile fiabilisé** : les événements tactiles ne sont plus confondus avec la souris (masque de source Android complet) et chaque doigt garde un identifiant stable quand un autre doigt se lève. Plus de saut de caméra en tournant la tête ; joystick + regard simultanés testés.
- **Contrôles tactiles visibles** : joystick et boutons agrandis et contrastés, visibles par défaut en mode « Toujours » (réglable : Toujours / Auto / Masqué).
- **Lisibilité** : nouvelle police bitmap grasse 5×9 (capitales, vraies minuscules, accents et ligature œ), tailles de texte et panneaux agrandis, textes raccourcis ou coupés sur plusieurs lignes, HUD et menus retravaillés.
- **Jour et nuit embellis** : crépuscules chauds, nuit lunaire bleutée plus lisible, étoiles et Voie lactée, lune et halo, aurores boréales animées, étoiles filantes, nuages éclairés, montagnes lointaines en silhouette, lucioles la nuit et pollen doré le jour, reflets et scintillements bioluminescents sur l'eau.
- **Montagnes et reliefs** : chaînes plus hautes et plus fréquentes, crêtes secondaires, pics enneigés ; apparition placée dans un vallon face aux sommets ; grottes débouchant parfois en surface.
- **Paramètres persistants** (écran Paramètres depuis le Titre ou la Pause, fichier `aetheria_settings.cfg`) : champ de vision 55°–95°, distance de rendu 2–8 chunks, sensibilités tactile et souris (×0,40 à ×2,00), mode des contrôles tactiles, réinitialisation.
- **Multi-mondes** (écran « Mes mondes ») : 4 emplacements, création avec graine aléatoire, touches `Hasard` / `Effacer`, saisie d'une graine au clavier tactile (1 à 4 294 967 295), lecture du résumé (graine, jour, phase, santé, éditions), suppression, reprise ; le dernier monde joué est mémorisé pour « Continuer ». L'emplacement 1 conserve le fichier `aetheria_save.bin` (compatible v0.5.0).

## Commandes

### Tactile (paysage)
- **Joystick virtuel** en bas à gauche (toujours visible par défaut) : glisser pour se déplacer.
- **Regard** : glisser un doigt sur la zone de droite (ou n'importe où hors commandes) ; le multi-touch joystick + regard fonctionne simultanément.
- **Boutons** en bas à droite : **Casser/Attaquer**, **Poser/Manger**, **Sauter** ; **Descendre** en créatif ; bouton contextuel **Tisser / Élan** près d'une balise.
- **HUD** en haut à droite : **Sac** (inventaire) et **Pause**. Barre rapide de 9 cases en bas.
- **Menus** : Titre (Nouvelle partie, Continuer, Mes mondes, Paramètres, Quitter), Pause (Reprendre, Sauvegarder, Créatif, Paramètres, Menu principal, Quitter), Paramètres (boutons `-`/`+`, `Changer`, `Réinitialiser`, `Retour`), Mes mondes (cartes + `Jouer` / `Nouveau` / `Suppr.`), Forge de graine (pavé numérique, `Effacer`, `Hasard`, `Forger ce monde`).

### Clavier / souris / manette
| Action | Clavier / souris | Manette |
|---|---|---|
| Se déplacer | `W A S D` (positions physiques, donc `Z Q S D` sur AZERTY) ou flèches | stick gauche |
| Regarder | souris (relative) | stick droit |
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
scripts/build_apk.sh 0.6.0 6       # -> releases/Aetheria-v0.6.0.apk (2 069 531 octets)
```

Le script compile les ressources avec `aapt2`, compile tous les `.cpp` avec `clang++ --target=aarch64-unknown-linux-android24`, lie `libmain.so` (pages 16 Ko, `--gc-sections`), empaquette et aligne le ZIP sans `zipalign` (`tools/pack_apk.py` : `.so` et `resources.arsc` stockés, `.so` alignés 16 384 octets, horodatages fixes), signe avec `apksigner` (v1+v2+v3, keystore de développement `android/aetheria.keystore` créé si absent) puis vérifie signature, alignement, manifeste binaire (`hasCode=false`, `extractNativeLibs=false`), absence de DEX et dépendances ELF.

Installation : `adb install -r releases/Aetheria-v0.6.0.apk`, ou copier l'APK sur l'appareil et l'ouvrir. Une copie de test est déposée dans `/storage/emulated/0/Download/Aetheria-v0.6.0.apk` (SHA-256 `88b551778102be521ee658a105aa9b3169b9496ca852cced38c4837d991ccc45`).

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

# exécution (361 vérifications, 26 captures PPM -> PNG)
rm -rf build/hosttmp build/shots && mkdir -p build/hosttmp build/shots
./build/aetheria_host --tmp build/hosttmp --shots build/shots
python3 tools/ppm2png.py build/shots build/shots
```

Options : `--size LxH` (ou `AETHERIA_SIZE=480x270`), `AETHERIA_RD=n` (rendu différé, accélère les tests), `AETHERIA_FULL_RENDER=1` (rendu à chaque trame), `AETHERIA_TIMING=1` (statistiques de trame), `--no-shots`.

Dernier résultat : **361 réussis, 0 échoué** (42,5 s ; seconde exécution sans captures : 361/0 en 36,7 s, autre graine aléatoire). Captures : `01_title` … `20_touch_controls` + `21_settings`, `22_worlds`, `23_world_seed`, `24_day_panorama`, `25_sunset_vista`, `26_aurora_night`.

## Arborescence

- `android/` : `AndroidManifest.xml`, ressources (`res/`), glue `android_entry.cpp` (cycle de vie NativeActivity, EGL, entrées tactiles/souris/manette avec identifiants de pointeurs stables, JNI immersif), keystore de développement.
- `src/core/` : maths, bruit, blocs, objets, inventaire/recettes, monde, génération (montagnes, grottes, bouches de grottes), maillage, lumière, physiques, entités/IA, sauvegarde, entrées.
- `src/gfx/` : rendu GLES3 (monde, ciel avec étoiles/aurores/montagnes lointaines, entités, particules lucioles/pollen, lignes, UI 2D), atlas procéduraux, police bitmap grasse 8×10.
- `src/audio/` : synthèse procédurale + OpenSL ES.
- `src/game/` : logique de jeu, HUD, menus (Paramètres, Mondes, Graine), contrôle tactile, paramètres persistants.
- `src/host/` : harnais de test et de capture hors écran.
- `scripts/build_apk.sh`, `tools/` : build APK, empaquetage/alignement, icône, conversion PNG, récupération des dépendances.
- `releases/` : APK signés par jalon (`Aetheria-v0.1.0.apk` … `Aetheria-v0.6.0.apk`).
- `BUILD_LOG.md` : journal complet de la session (heures, décisions, bugs, tests, limites).

## Limites connues

- **v0.6.0 non encore testée sur téléphone réel** : l'APK est validé statiquement (signature, alignement, manifeste, ELF, reproductibilité) et par le harnais hôte (361 vérifications, 26 captures) ; la version 0.5.0 avait été testée avec succès par l'utilisateur sur son téléphone, mais les correctifs tactiles et les nouveaux écrans doivent être confirmés sur l'appareil.
- `RUNPATH` de `libmain.so` pointe vers un chemin Termux absent sur Android (inoffensif : les bibliothèques système et `libc++_shared.so` empaquetée sont trouvées par les chemins par défaut).
- Keystore de développement à remplacer pour une publication.
- Audio non vérifiable à l'oreille dans le harnais hôte (OpenSL ES n'est actif que sur Android).
- Performances GPU réelles non mesurées ; les effets ajoutés (ciel, particules) restent légers mais la distance de rendu 8 chunks dépend du téléphone.
- La sauvegarde binaire reste en version 1 (pas de nom de monde personnalisé) ; les mondes sont identifiés par leur emplacement et leur graine.

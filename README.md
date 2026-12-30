# AETHERIA — Sève & Échos

Jeu original de survie et de construction voxel pour Android (arm64-v8a, API 24+), écrit en C++23 sans Gradle, sans Android Studio et sans une seule ligne de Java/DEX : `android.app.NativeActivity` + `libmain.so`, OpenGL ES 3.0 / EGL, OpenSL ES, sauvegarde binaire maison. Tous les contenus (textures, icônes, police avec accents français, sons, interface, ciel) sont générés procéduralement par le code.

Version actuelle : **0.6.0 « Renaissance »** (`releases/Aetheria-v0.6.0.apk`, versionCode 7, nouveau tag `v0.6.0-renaissance` ; le jalon précédent reste accessible au tag `v0.6.0`, versionCode 6).

> **Projet open source (licence MIT)** : le code C++23 complet, les scripts de build et tous les APK sont publiés sur GitHub — **[github.com/SamirGPT/Aetheria](https://github.com/SamirGPT/Aetheria)** — pour que chacun puisse étudier, améliorer, modifier et redistribuer le jeu librement. Voir [Téléchargement](#téléchargement) et [Licence](#licence).

## Aperçu en images

| | |
|---|---|
| ![Écran titre](docs/screenshots/titre.png) | ![Jeu de jour](docs/screenshots/jeu-jour.png) |
| *Écran titre à l'heure dorée* | *Prairie, forêt d'ambre et reliefs au petit matin* |
| ![Horizon LOD](docs/screenshots/horizon-lod.png) | ![Crépuscule](docs/screenshots/crepuscule.png) |
| *Horizon lointain (LOD) : rivière, forêt, désert et mer* | *Crépuscule sur les montagnes* |
| ![Aurores boréales](docs/screenshots/aurores.png) | ![Nouvelles créatures](docs/screenshots/creatures.png) |
| *Nuit lunaire et aurores boréales* | *Lièvre d'Éther, Cerf des Brumes et Papillon de Sève* |
| ![Atlas des biomes](docs/screenshots/atlas.png) | ![Commandes](docs/screenshots/commandes.png) |
| *Atlas des 12 biomes* | *Écran Commandes (clavier/souris, tactile, manette)* |

## Téléchargement

- **Release GitHub avec tous les APK joints** : [github.com/SamirGPT/Aetheria/releases/tag/v0.6.0-renaissance](https://github.com/SamirGPT/Aetheria/releases/tag/v0.6.0-renaissance)
- **APK signé prêt à installer** : [`releases/Aetheria-v0.6.0.apk`](releases/Aetheria-v0.6.0.apk) (2 163 738 octets, versionCode 7, Android 7.0+ arm64-v8a)
- **SHA-256** : `3eb4e211918d908fd3437a0f752d1c249885a3af0a5437a0c593e7aea53487e4`
- **Tous les jalons** : `releases/Aetheria-v0.1.0.apk` … `releases/Aetheria-v0.6.0.apk`
- **Reconstruire soi-même** : voir [Construction et APK](#construction-et-apk) (aucun Gradle ni Android Studio requis ; Termux + clang + aapt2 suffisent)

## Identité et mécanique originale : le Tissage d'Écho

- **Survie** : santé, faim, Sève (ressource d'Aetheria) et froid lunaire. La nuit, hors d'un abri, d'un dôme ou d'une flamme proche, le froid monte ; à 99 il gèle et ronge la santé. La faim à zéro fait fondre la santé. La journée complète dure 15 minutes (900 s) : jour, crépuscule, nuit lunaire.
- **Chaleur des flammes** : une Torche d'Écho, une Lampe de Sève ou une poche de braise à moins de 4 blocs repousse le froid lunaire et réchauffe (en plus des abris et des dômes).
- **Tissage d'Écho** : posez des Balises d'Écho (Établi requis), puis reliez-les avec l'action d'Écho (`E` / bouton tactile « Tisser »). Chaque balise accepte jusqu'à 2 liens, portée 28 blocs ; les réseaux se chaînent.
- **Dôme protecteur** : deux balises liées et actives créent un dôme (rayon 8) qui régénère la santé et la Sève (+6/s), bloque le froid, interdit l'apparition des hostiles, ralentit et brûle les Rôdeurs et Volanciels.
- **Élan** : depuis une balise liée, l'action d'Écho (`E`) téléporte vers une autre balise du réseau pour 15 Sève (recharge 8 s).
- **Mondes** : 4 emplacements de sauvegarde indépendants (graines différentes, saisie tactile ou tirage au hasard) ; **12 biomes** (Océan de Sève, Plaines d'Émeraude, Forêt d'Ambre, Désert de Cuivre, Pics de Givre, Bassins de Braise, Taïga des Cimes, Savane Dorée, Marais des Brumes, Bosquet de Cerisiers, Jungle de Sève, Toundra Polaire), chaînes de montagnes neigeuses, **rivières et lacs** creusés dans les vallées, plateaux et mesas, entrées de grottes en surface, grottes 3D, minerais (charbon, fer, Aether), **10 essences d'arbres** (dont cerisiers d'Aether, sapins des cimes, acacias dorés, palétuviers, champignons géants), flore variée par biome (fougères, roseaux, lianes, varechs lumineux, nénuphars, tapis de mousse, fleurs, buissons secs), cactus. L'apparition est choisie dans un vallon plat offrant une vue sur les montagnes.
- **Découverte** : les biomes explorés sont suivis sur 12 (compteur et Atlas des biomes, message lors d'un nouveau biome).
- **Créatures** : Trotteur (passif, fuit quand on le blesse, lâche viande et fibres), Lumibiche (passif volant, poussière lumineuse), **Lièvre d'Éther** (rapide, bondit et fuit, 6 PV, viande et fibres), **Cerf des Brumes** (grand, longues pattes et bois lumineux, 22 PV, 2–3 viandes), **Papillon de Sève** (vol erratique, 4 palettes de couleurs, 1 PV, chance de Poussière de Lumen), Rôdeur d'Ombre (hostile nocturne, éclat d'ombre), Volanciel (hostile volant, plonge sur le joueur).
- **Artisanat** : 18 recettes (planches, bâtons, établi, torches, pierre taillée, grès, lampe de Sève, balise, cristal d'Aether + 9 améliorations d'équipement : pioche, épée, armure en paliers Pierre → Fer → Aether). Les recettes avancées demandent un Établi à proximité.
- **Créatif** : activable depuis la pause (vol, palette de blocs, artisanat gratuit, aucune chute ni dégât).

## Nouveautés v0.6.0 — Renaissance

Refonte complète du moteur et du monde pour passer du « Minecraft 2010 » à un voxel moderne, dépaysant et fluide, tout en conservant les acquis de la v0.6.0 (tactile fiable, sauvegardes, paramètres persistants).

- **Monde « Renaissance » (12 biomes)** : climat multi-bruit (continentalité, érosion, humidité, température, étrangeté), relief par domain warping multi-échelle, crêtes ridged pondérées, plateaux adoucis, réseau de rivières et lacs par vallées inondées, grottes 3D 2×2×2, arbres inter-chunks, bouches de grottes conservées. Atlas 8×8 (62 tuiles) et 51 blocs, 38 objets. **25 nouveaux blocs/tuiles** (podzol, mousse, boue, glace, roche moussue, bois de sapin/cerisier/acacia/palétuvier, champignon géant, roseaux, fougères, fleurs, buisson sec, nénuphar, varech, liane, tapis de mousse…). Teintes de biome par sommet (herbe, feuillage, eau), feuillage lissé sur rayon 2 pour des canopées homogènes.
- **Créatures supplémentaires** : Lièvre d'Éther, Cerf des Brumes et Papillon de Sève (IA, tailles, PV, butins, sons, rendu cube détaillé et spawn par biome ; jusqu'à 48 entités).
- **Horizon lointain (LOD) jusqu'à 16 chunks** : chunks détaillés jusqu'à 8 chunks (maillage fin, arbres, flore) puis maillage LOD de 8×8 blocs (sommets + falaises + nappe d'eau simplifiée) jusqu'à 16 chunks, sans recalcul inutile (clé `farKey_`), avec teinte de biome et variation par cellule. Distance de rendu réglable de 2 à 16 chunks, LOD activable/désactivable.
- **Performance** : sommets GPU compacts de 24 octets (`GpuVertex`), libération des copies CPU des maillages après envoi au GPU, tri des chunks proche → loin (opaque) et loin → proche (eau), culling frustum, cache de colonnes 65 536 entrées, `maxY` par chunk, seuils de grottes resserrés et canopées amincies (≈ 15 100–15 400 sommets solides/chunk).
- **Menus complets** : écran titre enrichi (Nouvelle partie, Continuer, Mes mondes, Paramètres, Quitter + Atlas / Commandes), Pause remaniée en grille (Reprendre, Sauvegarder, Créatif, Paramètres, Atlas, Commandes, Statistiques, Menu principal, Quitter), **Atlas des biomes** (12 fiches illustrées : palette, description, Découvert / Inexploré, suivi x/12), **Commandes** (clavier & souris, tactile, manette + conseils de survie), **Statistiques** (12 compteurs de session : temps de jeu, jour & phase, graine, biomes découverts, distance parcourue, blocs minés, blocs posés, créatures vaincues, morts, chunks chargés, créatures actives, créatures apparues). Les sous-écrans s'ouvrent depuis le Titre (Atlas, Commandes) ou la Pause (Atlas, Commandes, Statistiques), avec onglets, croix de fermeture et retour par Échap.
- **Nouveaux réglages persistants** (8 lignes dans Paramètres, fichier `aetheria_settings.cfg`) : en plus de FOV 55°–95°, distance de rendu **2–16 chunks**, sensibilités tactile et souris, mode tactile (Toujours / Auto / Masqué) → **axe Y inversé**, **horizon lointain (LOD)**, **effets ambiants** (lucioles, pollen, aurores, étoiles filantes) ; réinitialisation et persistance disque.
- **Tactile fiabilisé** (acquis v0.6.0 conservé) : sources Android distinguées, identifiants de doigts stables en multi-touch, joystick + regard simultanés ; contrôles visibles et agrandis.
- **Lisibilité et ciels** : police bitmap grasse 5×9 avec accents, texte et panneaux agrandis ; crépuscules chauds, nuit lunaire bleutée, étoiles, Voie lactée, lune et halo, aurores boréales, étoiles filantes, nuages éclairés, montagnes lointaines en silhouette, lucioles et pollen doré, reflets sur l'eau. Fond du titre à l'heure dorée.
- **Recherche** : 3 vidéos sources analysées (sous-titres extraits par `tools/yt_subs.py`, transcriptions dans `docs/research/transcripts/`, synthèse dans `docs/research/RENAISSANCE_NOTES.md`) : bruit fractal, domain warping, Voronoi, mesas, érosion, faces cachées, tri des chunks, LOD, `glMultiDrawElementsIndirect`, greedy meshing… Les techniques retenues sont documentées dans la synthèse.

## Commandes

### Tactile (paysage)
- **Joystick virtuel** en bas à gauche (toujours visible par défaut) : glisser pour se déplacer.
- **Regard** : glisser un doigt sur la zone de droite (ou n'importe où hors commandes) ; le multi-touch joystick + regard fonctionne simultanément.
- **Boutons** en bas à droite : **Casser/Attaquer**, **Poser/Manger**, **Sauter** ; **Descendre** en créatif ; bouton contextuel **Tisser / Élan** près d'une balise.
- **HUD** en haut à droite : **Sac** (inventaire) et **Pause**. Barre rapide de 9 cases en bas.
- **Menus** : Titre (Nouvelle partie, Continuer, Mes mondes, Paramètres, Quitter, Atlas, Commandes), Pause (Reprendre, Sauvegarder, Créatif, Paramètres, Atlas, Commandes, Statistiques, Menu principal, Quitter), Paramètres (8 réglages : `-`/`+`, `Changer`, `Basculer`, `Réinitialiser`, `Retour`), Atlas / Commandes / Statistiques (onglets en haut à droite + croix), Mes mondes (cartes + `Jouer` / `Nouveau` / `Suppr.`), Forge de graine (pavé numérique, `Effacer`, `Hasard`, `Forger ce monde`).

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
scripts/build_apk.sh 0.6.0 7       # -> releases/Aetheria-v0.6.0.apk (2 163 738 octets, versionCode 7)
```

Le script compile les ressources avec `aapt2`, compile tous les `.cpp` avec `clang++ --target=aarch64-unknown-linux-android24`, lie `libmain.so` (pages 16 Ko, `--gc-sections`), empaquette et aligne le ZIP sans `zipalign` (`tools/pack_apk.py` : `.so` et `resources.arsc` stockés, `.so` alignés 16 384 octets, horodatages fixes), signe avec `apksigner` (v1+v2+v3, keystore de développement `android/aetheria.keystore` créé si absent) puis vérifie signature, alignement, manifeste binaire (`hasCode=false`, `extractNativeLibs=false`), absence de DEX et dépendances ELF. Les valeurs par défaut du script sont `0.6.0` et `7`.

Installation : `adb install -r releases/Aetheria-v0.6.0.apk`, ou copier l'APK sur l'appareil et l'ouvrir. Une copie de test est déposée dans `/storage/emulated/0/Download/Aetheria-v0.6.0.apk` (SHA-256 `3eb4e211918d908fd3437a0f752d1c249885a3af0a5437a0c593e7aea53487e4`).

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

# exécution (433 vérifications, 32 captures PPM -> PNG)
rm -rf build/hosttmp build/shots && mkdir -p build/hosttmp build/shots
./build/aetheria_host --tmp build/hosttmp --shots build/shots
python3 tools/ppm2png.py build/shots build/shots
```

Options : `--size LxH` (ou `AETHERIA_SIZE=480x270`), `AETHERIA_RD=n` (rendu différé, accélère les tests), `AETHERIA_FULL_RENDER=1` (rendu à chaque trame), `AETHERIA_TIMING=1` (statistiques de trame), `--no-shots`, `AETHERIA_QUICK_SHOTS=1` (7 captures LOD/sol en 25 s, 82 vérifications).

Dernier résultat : **433 réussis, 0 échoué** (44,2 s ; 434 lorsque le premier bloc cassé au hasard est un bloc à butin garanti — la vérification conditionnelle de butin s'ajoute alors). Captures : `01_title` … `26_aurora_night` + `27_nouvelles_creatures`, `28_horizon_lod`, `29_stats_pause`, `30_atlas_game`, `31_atlas_title`, `32_commands` (32 captures).

## Arborescence

- `android/` : `AndroidManifest.xml`, ressources (`res/`), glue `android_entry.cpp` (cycle de vie NativeActivity, EGL, entrées tactiles/souris/manette avec identifiants de pointeurs stables, JNI immersif), keystore de développement.
- `src/core/` : maths, bruit, blocs (51), objets (38), inventaire/recettes, monde (12 biomes, rivières/lacs, cache de colonnes), génération (reliefs, grottes, arbres, flore), maillage (teintes de biome, feuillage lissé), lumière, physiques, entités/IA (7 créatures + objets au sol), sauvegarde, entrées.
- `src/gfx/` : rendu GLES3 (monde, LOD lointain 8×8 jusqu'à 16 chunks, eau, ciel avec étoiles/aurores/montagnes lointaines, entités, particules lucioles/pollen, lignes, UI 2D), atlas procéduraux 8×8, police bitmap grasse 5×9.
- `src/audio/` : synthèse procédurale + OpenSL ES.
- `src/game/` : logique de jeu, HUD, menus (Atlas, Commandes, Statistiques, Paramètres, Mondes, Graine), contrôle tactile, paramètres persistants, compteurs de session.
- `src/host/` : harnais de test et de capture hors écran.
- `scripts/build_apk.sh`, `tools/` : build APK, empaquetage/alignement, icône, conversion PNG, extraction de sous-titres (`yt_subs.py`), récupération des dépendances.
- `docs/research/` : transcriptions des vidéos sources et synthèse `RENAISSANCE_NOTES.md`.
- `releases/` : APK signés par jalon (`Aetheria-v0.1.0.apk` … `Aetheria-v0.6.0.apk`).
- `BUILD_LOG.md` : journal complet de la session (heures, décisions, bugs, tests, limites).

## Limites connues

- **APK non testé sur téléphone réel par l'agent** (pas d'adb/root) : validé statiquement (signature v1+v2+v3, alignement 16 Ko, manifeste `hasCode=false`, ELF, reproductibilité bit à bit) et par le harnais hôte (433/0, 32 captures). La version 0.5.0 avait été testée avec succès par l'utilisateur ; les nouveautés Renaissance (LOD, nouveaux écrans, nouvelles créatures, réglages) restent à confirmer sur l'appareil.
- **LOD lointain** : volontairement grossier (cellules de 8×8 blocs, couleur unie par tuile, sans arbres ni relief fin) ; la jonction détaillé/LOD est visible de près (bande d'eau ou marche de 8 blocs) et les cellules sous-marines ne dessinent pas de fond. Les performances GPU réelles du LOD à 16 chunks ne sont pas mesurées sur téléphone.
- **Statistiques** : compteurs de session (remis à zéro à chaque nouvelle partie ou chargement), non sauvegardés sur disque ; les biomes découverts sont eux reconstruits à partir du monde courant.
- `RUNPATH` de `libmain.so` pointe vers un chemin Termux absent sur Android (inoffensif : les bibliothèques système et `libc++_shared.so` empaquetée sont trouvées par les chemins par défaut).
- Keystore de développement à remplacer pour une publication.
- Audio non vérifiable à l'oreille dans le harnais hôte (OpenSL ES n'est actif que sur Android).
- La sauvegarde binaire reste en version 1 (pas de nom de monde personnalisé) ; les mondes sont identifiés par leur emplacement et leur graine.
- Greedy meshing et rendu indirect (`glMultiDrawElementsIndirect`) étudiés dans les vidéos mais non implémentés (gain jugé incertain face au risque de régression) ; tri des chunks, LOD, sommets compacts et culling frustum retenus.

## Licence

Projet publié sous **licence MIT** (voir [`LICENSE`](LICENSE)) : vous pouvez utiliser, copier, modifier, fusionner, publier, distribuer, sous-licencier et/ou vendre des copies du logiciel, à condition de conserver l'avis de copyright et la licence. Le logiciel est fourni « tel quel », sans garantie.

Les contributions, correctifs, nouveaux biomes, créatures, optimisations ou traductions sont les bienvenus via des *issues* et des *pull requests* sur GitHub.

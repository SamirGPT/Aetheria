# AETHERIA — Renaissance : notes de recherche et décisions techniques

Ce document synthétise les techniques étudiées pour l'itération « Renaissance » de
AETHERIA — Sève & Échos (v0.6.0, second souffle) et indique ce qui a été retenu,
adapté ou volontairement écarté pour un jeu voxel C++23 sur Android arm64-v8a
(OpenGL ES 3.0, sans Gradle, un seul `libmain.so`).

## 1. Sources

### 1.1 Vidéos YouTube (sous-titres extraits par `tools/yt_subs.py`)

| ID | Titre | Sujet | Transcript |
|----|-------|-------|------------|
| `QF2Nj1zME40` | *Game terrain generation is pretty simple, actually* (IGoByLotsOfNames) | Génération de terrain procédurale | `transcripts/QF2Nj1zME40_game-terrain-generation-is-pretty-simple.txt` |
| `gFX7Di2aTCY` | *I Remade Minecraft But Optimized!* (Low Level Game Dev) | Rendu de quads instanciés, multi-draw indirect, pool GPU | `transcripts/gFX7Di2aTCY_i-remade-minecraft-but-optimized.txt` |
| `40JzyaOYJeY` | *I Optimised My Game Engine Up To 12000 FPS* (Vercidium) | Greedy meshing, vertex 32 bits, instancing, culling | `transcripts/40JzyaOYJeY_i-optimised-my-game-engine-up-to-12000-fps.txt` |

L'extraction se fait sans dépendance Python via `tools/yt_subs.py` (page HTML →
`captionTracks` → timedtext JSON3/XML/VTT, regroupement en phrases, métadonnées
`.meta.txt`). Le timedtext direct étant bloqué dans cet environnement (HTTP 200
vide), le script bascule automatiquement sur `yt-dlp` (`--backend auto`).

### 1.2 Références écrites

- **Red Blob Games** — *Polygonal Map Generation for the Fantasy Map Generator* et
  articles sur le climat : continentalité, érosion par pente, température,
  humidité, bizarrerie (*weirdness*), chaînes de montagnes par crêtes, plateaux,
  *domain warping*.
- **Inigo Quilez (iq)** — *fBm*, *domain warping*, *terrain* : empilement d'octaves,
  déformation du domaine par un bruit de plus basse fréquence.
- **0fps (Mikola Lysenko)** — *Meshing in a Minecraft Game* : greedy meshing 2D,
  fusion des quads de même matériau/lumière/teinte.
- **runevision** — érosion hydraulique et thermique de terrain, dépôt de sédiments.
- **FastNoiseLite / FastNoise** — outils de visualisation de bruits (cf. vidéo 1).

## 2. Génération de terrain

### 2.1 Enseignements de `QF2Nj1zME40`

1. Un bruit fractal (fBm) est la brique de base : plusieurs octaves de Perlin
   additionnées avec une amplitude décroissante.
2. **`noise^4`** : élever le bruit à une puissance > 1 aplatit les valeurs basses
   et exagère les hautes → vastes plaines parsemées de montagnes.
3. **`-abs(noise)`** : replier le bruit autour de zéro pour obtenir des crêtes
   continues (chaînes de montagnes) plutôt que des pics isolés.
4. **Voronoi / bruit cellulaire** : distances aux germes pour des motifs
   géologiques ou de végétation en cellules.
5. **Domain warping** : `hauteur(x, z) = bruit(x + a·bruit2(x, z), z + a·bruit3(x, z))`
   → reliefs déchiquetés, vallées sinueuses.
6. **Hauteurs arrondies** (mesas) : quantifier la hauteur par paliers → plateaux
   à flancs raides.
7. **Matériau par niveau Y et par pente** : `pente = Δhauteur / Δdistance`
   (rise-over-run) ; forte pente → pierre, faible pente → herbe/terre.
8. Érosion (simulation) et dérivées analytiques : mentionnées comme niveau
   supérieur, non nécessaires ici.

### 2.2 Enseignements de `gFX7Di2aTCY`

- Ne dessiner que les **faces exposées** des cubes (pas de faces intérieures).
- **Instancing de quads** : la géométrie d'une face est fixe ; seules varient la
  forme (6 directions), la texture, la position et la lumière.
  - Tout tenir en **4 entiers par face** : (shape/texture 16+16 bits), x, z
    entiers, y sur 16 bits + lumières (4 bits chacune) + flags.
  - Normales recalculées dans le vertex shader à partir de `gl_VertexID`.
  - **Triangle fan** : 4 exécutions de vertex shader au lieu de 6 (vertex
    partagé réutilisé), pas d'index buffer.
- **Tri des chunks de proche en proche** pour réduire l'overdraw ; le Z-prepass
  est jugé peu utile combiné au tri.
- **Pool de géométrie unifié** + `glMultiDrawElementsIndirect` : des milliers de
  draw calls réduits à un seul ; les draw calls ne sont pas le goulot principal
  tant que l'état GPU est bien préparé.
- Culling frustum, rayon de chargement circulaire, bindless (non requis ici).
- Toujours mesurer (outils de profilage par système).

### 2.3 Enseignements de `40JzyaOYJeY`

- Chunks de 32³ en démonstration ; nous restons à 16×16×128 (colonne complète,
  adaptée au streaming mémoire mobile).
- Suppression des faces entre deux voxels opaques : 115 M → 1,2 M triangles dans
  la démo.
- **Greedy meshing 2D** : fusionner les quads coplanaires adjacents de même
  matériau → 79 k triangles. La fusion dans les deux directions vient après
  l'étape 4.
- **Vertex 32 bits** : 6 bits x, 6 bits y, 6 bits z, 3 bits normale, 7 bits
  texture (ids < 128) ; le shader déballe par masques et décalages ; position du
  chunk passée en uniforme.
- **Instancing** d'une face de base (strip de 4 vertices) : les données 32 bits
  servent d'attributs d'instance.
- `glMultiDrawElementsIndirect` + SSBO des positions de chunks + `gl_DrawID`.
- **6 meshes par chunk par direction de face** pour le culling CPU ; faces
  combinées sur 2 directions.

### 2.4 Ce que nous avons retenu pour AETHERIA

| Technique | Décision | Mise en œuvre |
|-----------|----------|---------------|
| fBm multi-octaves | **Retenu** | `fbm()` dans `worldgen.cpp` |
| Domain warping multi-échelle | **Retenu** | déformation des coordonnées par deux bruits basse fréquence avant le fBm |
| Climat multi-bruit | **Retenu** | continentalité, érosion, température, humidité, bizarrerie ; 12 biomes |
| `-abs(noise)` pondéré | **Retenu** | crêtes `ridged()` pour les chaînes de montagnes (Pics) |
| `noise^p` pour plaines/montagnes | **Retenu** | courbe de continentalité et atténuation des plaines |
| Plateaux adoucis (terrasses) | **Retenu** | quantification douce sur les zones de relief élevé |
| Matériau par pente (rise-over-run) | **Retenu** | pente locale → pierre/neige/herbe dans `TerrainColumn` |
| Rivières et lacs par vallées | **Retenu** | seuil de vallée + niveau d'eau douce ; lacs intérieurs |
| Grottes 2×2×2 | **Retenu** | bruit 3D seuillé à deux échelles |
| Érosion simulée | **Écarté** | coût CPU hors budget mobile ; remplacée par pente + dépôts |
| Faces exposées uniquement | **Déjà en place** | `mesher.cpp` |
| Greedy meshing 2D | **Évalué** | le maillage actuel est déjà en faces exposées avec un seul buffer par chunk ; le surcoût CPU de fusion n'est pas rentable sur mobile (goulot = streaming/génération, pas les draw calls) |
| Instancing / multi-draw indirect | **Écarté (v1)** | `glMultiDrawElementsIndirect` non exposé par GLES 3.0 ; l'instancing de quads imposerait de déplacer teinte/lumière/UV en attributs d'instance et de réécrire le shader monde |
| Vertex compact 32 bits | **Écarté (v1)** | nos chunks font 128 de haut (> 6 bits) et le shader utilise teinte biome + lumière + 3 couleurs ; 11 floats/vertex reste raisonnable pour 16 chunks de rayon |
| Tri proche → loin | **Retenu** | chunks triés par distance avant dessin, eau après l'opaque |
| LOD lointain | **Retenu** | grille de cellules de 8×8 chunks autour du joueur, colorée par biome, jusqu'à 16 chunks de rayon détaillé + horizon |
| Cache de colonnes | **Retenu** | `colCache_` de 65 536 entrées, génération ~4 ms/chunk |

## 3. Rendu et monde vivant

- **12 biomes** : Océan, Plaines, Forêt, Désert, Pics, Braise, Taïga, Savane,
  Marais, Cerisiers, Jungle, Toundra — chacun avec palette propre
  (`BiomeColors`), flore et essences dédiées (10 types d'arbres).
- **Teinte par sommet** (`Vertex{r,g,b}` en attribut 3) : herbe, feuillage, eau et
  plantes prennent la couleur du biome, ce qui rend chaque région lisible.
- **Feuillage** : texture plus pleine et moins bruitée, palette par essence (ambre,
  sapin, cerisier rose, acacia doré, palétuvier, jungle, champignon géant).
- **Brume réduite** : `fogStart` repoussé (50 % de la portée), `fogEnd` calé sur
  la distance de rendu, LOD au-delà pour voir les montagnes à l'horizon.
- **Ciel** : dégradé zénith/horizon, astres, étoiles filantes, aurores, nuages
  conservés et intensifiés.
- **Distance de rendu** : réglable de 2 à 16 chunks (détaillés), avec LOD
  au-delà ; budget adaptatif pour tenir la fluidité.

## 4. Outils

- `tools/yt_subs.py` — extraction des sous-titres YouTube (HTML + timedtext +
  repli `yt-dlp`), sortie texte lisible et `.meta.txt`.
- `docs/research/transcripts/` — transcripts complets des 3 vidéos.
- Harnais hôte (`src/host/host_main.cpp`) — tests unitaires, simulation de jeu
  et captures PNG pour valider chaque itération.

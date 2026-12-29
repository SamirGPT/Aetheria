#include "world.hpp"
#include "items.hpp"
#include <algorithm>
#include <cmath>

namespace aetheria {

// ===========================================================================
// AETHERIA « Renaissance » — génération procédurale multi-échelle
// Inspirée des techniques modernes : domaine warpé (Quilez), climat multi-bruit
// (continentalité, érosion, humidité, température, bizarrerie), chaînes de
// montagnes par bruit ridged multifractal pondéré (Red Blob Games), rivières &
// lacs par réseau de vallées, plateaux adoucis, grottes 3D échantillonnées en
// cellules 2×2×2, biomes fondus par le climat et flore/topographie par biome.
// ===========================================================================

static const char* kBiomeNames[] = {
    "Océan de Sève", "Plaines d'Émeraude", "Forêt d'Ambre", "Désert de Cuivre",
    "Pics de Givre", "Bassins de Braise", "Taïga des Cimes", "Savane Dorée",
    "Marais des Brumes", "Bosquet de Cerisiers", "Jungle de Sève", "Toundra Polaire",
};
const char* biomeName(Biome b) {
    int i = int(b);
    return (i >= 0 && i < int(Biome::Count)) ? kBiomeNames[i] : "Inconnu";
}

// Teintes procédurales par biome. Les textures d'herbe, de feuilles et de plantes
// sont volontairement neutres et claires : ces multiplicateurs donnent leur couleur
// finale, ce qui permet des dégradés doux et des feuillages propres à chaque biome.
BiomeColors biomeColorsFor(Biome b) {
    BiomeColors c;
    switch (b) {
        case Biome::Ocean:
            c.grass = {0.46f, 0.78f, 0.62f}; c.foliage = {0.40f, 0.72f, 0.56f}; c.water = {0.74f, 0.92f, 1.02f}; break;
        case Biome::Plaines:
            c.grass = {0.62f, 0.96f, 0.42f}; c.foliage = {0.56f, 0.86f, 0.42f}; c.water = {0.88f, 0.98f, 1.02f}; break;
        case Biome::Foret:
            c.grass = {0.68f, 0.88f, 0.38f}; c.foliage = {1.08f, 0.61f, 0.25f}; c.water = {0.86f, 0.96f, 1.00f}; break;
        case Biome::Desert:
            c.grass = {0.94f, 0.82f, 0.46f}; c.foliage = {0.78f, 0.72f, 0.44f}; c.water = {0.84f, 0.98f, 1.04f}; break;
        case Biome::Pics:
            c.grass = {0.60f, 0.80f, 0.72f}; c.foliage = {0.58f, 0.74f, 0.78f}; c.water = {0.82f, 0.95f, 1.08f}; break;
        case Biome::Braise:
            c.grass = {0.54f, 0.43f, 0.35f}; c.foliage = {0.68f, 0.37f, 0.25f}; c.water = {1.06f, 0.74f, 0.62f}; break;
        case Biome::Taiga:
            c.grass = {0.48f, 0.74f, 0.56f}; c.foliage = {0.30f, 0.54f, 0.44f}; c.water = {0.80f, 0.95f, 1.06f}; break;
        case Biome::Savane:
            c.grass = {1.04f, 0.82f, 0.34f}; c.foliage = {0.82f, 0.74f, 0.36f}; c.water = {0.90f, 0.98f, 0.98f}; break;
        case Biome::Marais:
            c.grass = {0.48f, 0.74f, 0.42f}; c.foliage = {0.36f, 0.57f, 0.35f}; c.water = {0.64f, 0.82f, 0.66f}; break;
        case Biome::Cerisiers:
            c.grass = {0.74f, 0.96f, 0.60f}; c.foliage = {1.12f, 0.68f, 0.90f}; c.water = {0.90f, 0.97f, 1.06f}; break;
        case Biome::Jungle:
            c.grass = {0.42f, 0.98f, 0.34f}; c.foliage = {0.34f, 0.88f, 0.35f}; c.water = {0.78f, 0.98f, 0.92f}; break;
        case Biome::Toundra:
            c.grass = {0.66f, 0.82f, 0.88f}; c.foliage = {0.78f, 0.86f, 0.95f}; c.water = {0.78f, 0.92f, 1.08f}; break;
        default: break;
    }
    return c;
}

namespace {
inline uint32_t h3(int x, int y, int z, uint32_t seed) { return hash3i(x, y, z, seed); }
inline uint32_t h2(int x, int z, uint32_t seed) { return hash3i(x, 0, z, seed); }
}

// ---------------------------------------------------------------------------
// Cache de colonnes (table directe 65 536 entrées) : accélère massivement la
// génération, les arbres inter-chunks, le streaming et le LOD lointain.
// ---------------------------------------------------------------------------
TerrainColumn World::terrainAt(int wx, int wz) const {
    if (colCache_.empty()) colCache_.resize(1u << 16);
    uint32_t idx = (uint32_t(wx) * 73856093u ^ uint32_t(wz) * 19349663u) & uint32_t(colCache_.size() - 1);
    ColCacheEntry& e = colCache_[idx];
    if (e.x != wx || e.z != wz) {
        e.col = computeTerrainAt(wx, wz);
        e.x = wx; e.z = wz;
    }
    return e.col;
}

TerrainColumn World::computeTerrainAt(int wx, int wz) const {
    TerrainColumn out;
    const float fx = float(wx), fz = float(wz);

    // Domaine warpé à deux échelles : casse les motifs de grille et les lignes droites.
    float w1x = noise_.fbm2(fx * 0.0016f + 11.3f, fz * 0.0016f - 7.1f, 3);
    float w1z = noise_.fbm2(fx * 0.0016f - 23.7f, fz * 0.0016f + 31.9f, 3);
    float wxq = fx + w1x * 44.0f;
    float wzq = fz + w1z * 44.0f;
    float w2x = noise_.noise2(fx * 0.0080f + 3.1f, fz * 0.0080f + 8.4f) * 11.0f;
    float w2z = noise_.noise2(fx * 0.0080f - 5.7f, fz * 0.0080f - 2.3f) * 11.0f;
    float wx2 = wxq + w2x, wz2 = wzq + w2z;

    // Champs climatiques et géomorphologiques à basses fréquences.
    float cont = noise_.fbm2(wxq * 0.00145f + 40.0f, wzq * 0.00145f - 60.0f, 5) * 2.0f + 0.09f;
    float ero  = noise_.fbm2(wxq * 0.00210f + 131.0f, wzq * 0.00210f - 73.0f, 4) * 1.85f;
    float temp = noise_.fbm2(wxq * 0.00100f + 300.0f, wzq * 0.00100f + 700.0f, 3) * 2.3f;
    float hum  = noise_.fbm2(wxq * 0.00125f - 500.0f, wzq * 0.00125f + 200.0f, 3) * 2.3f;
    float weird = noise_.fbm2(wxq * 0.00320f - 90.0f, wzq * 0.00320f + 40.0f, 2) * 2.0f;
    float ridge = noise_.ridged2(wxq * 0.0042f + 50.0f, wzq * 0.0042f - 30.0f, 4);
    float ridgeB = noise_.ridged2(wx2 * 0.0095f + 17.0f, wz2 * 0.0095f - 41.0f, 3);
    float ridgeC = noise_.ridged2(fx * 0.0210f + 13.0f, fz * 0.0210f + 7.0f, 2);
    float detail = noise_.fbm2(wx2 * 0.0240f + 80.0f, wz2 * 0.0240f - 20.0f, 3) * 1.5f;

    float h;
    if (cont < -0.10f) {
        h = 43.0f + (cont + 0.10f) * 58.0f + detail * 2.2f;
        h = clampf(h, 8.0f, 43.2f);
    } else {
        float land = smoothstepf(-0.10f, 0.28f, cont);
        float rugged = 1.0f - smoothstepf(-0.30f, 0.42f, ero); // 1 = reliefs escarpés, 0 = plaines douces
        h = 43.2f + land * 9.5f;
        float roll = noise_.fbm2(wx2 * 0.0055f + 9.0f, wz2 * 0.0055f - 4.0f, 4) * 5.6f;
        h += roll * (0.55f + 0.55f * (1.0f - land * 0.45f));
        h += detail * (1.1f + land * 1.5f);
        // Chaînes de montagnes : masque continental × crête, atténué par l'érosion.
        float rangeMask = smoothstepf(0.02f, 0.42f, cont) * smoothstepf(0.16f, 0.66f, ridge);
        float eroMask = 0.26f + 0.74f * rugged;
        float mf = ridge * 0.62f + ridgeB * 0.26f * ridge + ridgeC * 0.12f * (ridge + ridgeB * 0.5f);
        float mountain = rangeMask * eroMask;
        h += mountain * 54.0f * (0.40f + 0.60f * mf);
        h += mountain * rugged * smoothstepf(0.35f, 0.90f, ridgeC) * 9.0f;
        // Plateaux et mesas : terrasses adoucies là où l'érosion est forte.
        float plateau = smoothstepf(0.18f, 0.52f, ero) * smoothstepf(-0.20f, 0.25f, weird) * smoothstepf(0.02f, 0.20f, cont);
        if (plateau > 0.01f) {
            const float stepH = 7.0f;
            float k = std::floor(h / stepH);
            float f = (h - k * stepH) / stepH;
            float shaped = (k + smoothstepf(0.18f, 0.82f, f)) * stepH;
            h = h + (shaped - h) * (plateau * 0.55f);
        }
        h = clampf(h, 4.0f, float(WORLD_H - 6));
    }

    // Rivières et lacs : zéros d'un bruit warpé + ondulation fine, creusés dans les terres basses et moyennes.
    float riverNoise = noise_.noise2(wxq * 0.0028f + 91.7f, wzq * 0.0028f - 37.3f);
    float riverWiggle = noise_.noise2(wx2 * 0.0110f + 5.1f, wz2 * 0.0110f - 8.2f) * 0.20f;
    float rw = std::fabs(riverNoise + riverWiggle);
    float riverCore = 1.0f - smoothstepf(0.014f, 0.060f, rw);
    float river = 0.0f;
    if (cont > -0.08f && h > float(SEA_LEVEL) - 1.5f) {
        float cap = 1.0f - smoothstepf(60.0f, 82.0f, h);
        float strength = riverCore * cap;
        if (strength > 0.001f) {
            float target = float(SEA_LEVEL) - 2.2f;
            h = h + (target - h) * (strength * 0.95f);
            river = strength;
        }
    }
    out.height = int(std::floor(h));
    out.continental = cont; out.erosion = ero; out.ridges = ridge; out.weirdness = weird; out.river = river;

    // Classification climatique (12 biomes).
    float altitudeCool = clampf((float(out.height) - float(SEA_LEVEL)) / 92.0f, 0.0f, 1.0f) * 0.95f;
    float cool = temp - altitudeCool * 0.72f;
    float wet = hum + cont * 0.10f;
    out.temperature = cool; out.humidity = wet;
    const bool lowCoast = out.height <= SEA_LEVEL + 2;

    Biome b;
    if (out.height <= SEA_LEVEL + 1 && cont < -0.02f) b = Biome::Ocean;
    else if (out.height >= 88 || (out.height >= 76 && cool < -0.24f) || cool < -0.66f) b = Biome::Pics;
    else if (cool < -0.24f) b = (wet > -0.06f ? Biome::Taiga : Biome::Toundra);
    else if (cool < -0.10f) b = (wet > 0.22f ? Biome::Taiga : (wet < -0.10f ? Biome::Toundra : Biome::Foret));
    else if (wet > 0.28f && cool > 0.10f) b = Biome::Jungle;
    else if (wet > 0.24f) b = (ero > 0.02f && out.height <= SEA_LEVEL + 16 && cont < 0.46f) ? Biome::Marais : Biome::Foret;
    else if (wet > 0.20f) b = (ero > 0.08f && out.height <= SEA_LEVEL + 12 && cont < 0.42f) ? Biome::Marais : Biome::Foret;
    else if (wet > 0.06f) b = (weird > 0.16f && cool > -0.08f && cool < 0.26f) ? Biome::Cerisiers : Biome::Foret;
    else if (wet > -0.12f) {
        if (weird > 0.20f && cool > -0.02f && cool < 0.26f) b = Biome::Cerisiers;
        else if (cool > 0.24f) b = Biome::Savane;
        else b = Biome::Plaines;
    } else {
        if (cool > 0.12f) b = (weird < -0.12f && ero < 0.35f) ? Biome::Braise : Biome::Desert;
        else if (cool < -0.05f) b = Biome::Toundra;
        else b = Biome::Savane;
    }
    if (b == Biome::Ocean && out.height > SEA_LEVEL) b = Biome::Plaines;
    out.biome = b;

    // Tuiles de surface (utilisées par le LOD lointain et cohérentes avec generateChunk).
    uint32_t hs = h2(wx, wz, seed_ ^ 0x5A17C0DEu);
    bool beach = lowCoast && out.height > SEA_LEVEL && b != Biome::Pics && b != Biome::Toundra && b != Biome::Braise && b != Biome::Marais;
    uint8_t top = TILE_GRASS_TOP, side = TILE_GRASS_SIDE;
    switch (b) {
        case Biome::Ocean:
            top = out.height >= SEA_LEVEL - 5 ? TILE_SAND : ((hs & 3u) == 0 ? TILE_GRAVEL : TILE_SAND);
            side = top; break;
        case Biome::Pics:
            top = (out.height >= 69 || cool < -0.42f) ? TILE_SNOW : (((hs % 9u) == 0) ? TILE_MOSSY_STONE : TILE_STONE);
            side = TILE_STONE; break;
        case Biome::Toundra:
            top = TILE_SNOW; side = TILE_PODZOL_SIDE; break;
        case Biome::Braise:
            top = (hs % 100u) < 12u ? TILE_EMBER : TILE_BASALT; side = TILE_BASALT; break;
        case Biome::Desert:
            top = TILE_SAND; side = TILE_SAND; break;
        case Biome::Marais:
            if (out.height <= SEA_LEVEL + 3 || river > 0.05f) { top = TILE_MUD; side = TILE_MUD; }
            else if ((hs % 3u) == 0) { top = TILE_MOSS_TOP; side = TILE_MOSS_SIDE; }
            else { top = TILE_MUD; side = TILE_MUD; }
            break;
        case Biome::Taiga:
            if ((hs % 100u) < 68u) { top = TILE_PODZOL_TOP; side = TILE_PODZOL_SIDE; }
            else if ((hs % 100u) < 82u) { top = TILE_MOSS_TOP; side = TILE_MOSS_SIDE; }
            else { top = TILE_GRASS_TOP; side = TILE_GRASS_SIDE; }
            break;
        case Biome::Foret: case Biome::Cerisiers:
            if (b == Biome::Foret && (hs % 6u) == 0) { top = TILE_PODZOL_TOP; side = TILE_PODZOL_SIDE; }
            else if ((hs % 11u) == 0) { top = TILE_MOSS_TOP; side = TILE_MOSS_SIDE; }
            break;
        case Biome::Jungle:
            if ((hs % 4u) == 0) { top = TILE_MOSS_TOP; side = TILE_MOSS_SIDE; }
            break;
        default: break;
    }
    if (beach) { top = TILE_SAND; side = TILE_SAND; }
    out.topTile = top; out.sideTile = side;
    return out;
}

Biome World::loadedBiomeAt(int wx, int wz) const {
    const Chunk* c = getChunk(floorDiv(wx, CHUNK_W), floorDiv(wz, CHUNK_W));
    if (c && c->generated) return Biome(c->biomes[c->colIdx(modPos(wx, CHUNK_W), modPos(wz, CHUNK_W))]);
    return terrainAt(wx, wz).biome;
}

bool World::surfaceCaveOpening(int wx, int wz) const {
    TerrainColumn tc = terrainAt(wx, wz);
    if (tc.biome == Biome::Ocean || tc.height <= SEA_LEVEL + 3 || tc.height >= 100) return false;
    float mouth = noise_.noise2(wx * 0.030f + 311.0f, wz * 0.030f - 127.0f);
    if (mouth <= 0.40f) return false;
    int h = tc.height;
    for (int y = h - 2; y <= h; ++y) {
        float sp = noise_.noise3(wx * 0.055f, y * 0.075f, wz * 0.055f);
        float ch = noise_.noise3(wx * 0.032f + 41.3f, y * 0.055f + 17.7f, wz * 0.032f - 73.1f);
        float wide = (y >= h - 2) ? 0.095f : 0.062f;
        float cmin = (y >= h - 2) ? -0.35f : -0.28f;
        if (std::fabs(sp) < wide && ch > cmin) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Génération d'un chunk : terrain, strates, grottes, eau/glace, minerais,
// arbres multi-essences, flore, rochers et cristaux.
// ---------------------------------------------------------------------------
void World::generateChunk(Chunk& c) {
    c.blocks.fill(0);
    c.maxY = 0;
    const int bx = c.cx * CHUNK_W, bz = c.cz * CHUNK_W;
    TerrainColumn cols[CHUNK_W][CHUNK_W];
    int heights[CHUNK_W][CHUNK_W];
    int topY = 0;

    // 1. Colonnes : strates, surface, eau
    for (int lz = 0; lz < CHUNK_W; ++lz) {
        for (int lx = 0; lx < CHUNK_W; ++lx) {
            int wx = bx + lx, wz = bz + lz;
            TerrainColumn tc = terrainAt(wx, wz);
            cols[lz][lx] = tc;
            c.biomes[c.colIdx(lx, lz)] = uint8_t(tc.biome);
            int h = std::clamp(tc.height, 4, WORLD_H - 6);
            heights[lz][lx] = h;
            Biome bio = tc.biome;
            uint32_t hs = h2(wx, wz, seed_ ^ 0x5A17C0DEu);
            c.blocks[c.idx(lx, 0, lz)] = BLOCK_BEDROCK;
            if ((h3(wx, 0, wz, seed_ ^ 0x1B0D3A11u) & 7u) == 0) c.blocks[c.idx(lx, 1, lz)] = BLOCK_BEDROCK;
            // Roche mère : deepstone en profondeur, stone au-dessus.
            for (int y = 1; y <= h; ++y) {
                uint8_t base = (y < 22) ? BLOCK_DEEPSTONE : BLOCK_STONE;
                c.blocks[c.idx(lx, y, lz)] = base;
            }
            // Choix du bloc de surface et du sous-sol.
            bool beach = h > SEA_LEVEL && h <= SEA_LEVEL + 2 && bio != Biome::Pics && bio != Biome::Toundra && bio != Biome::Braise && bio != Biome::Marais;
            uint8_t topB = BLOCK_GRASS, subB = BLOCK_DIRT, deepB = BLOCK_STONE;
            int soilDepth = 3;
            switch (bio) {
                case Biome::Ocean:
                    topB = (h >= SEA_LEVEL - 5) ? BLOCK_SAND : (((hs & 3u) == 0) ? BLOCK_GRAVEL : BLOCK_SAND);
                    subB = ((hs & 7u) == 0) ? BLOCK_GRAVEL : BLOCK_SAND; deepB = BLOCK_STONE; break;
                case Biome::Desert:
                    topB = BLOCK_SAND; subB = BLOCK_SAND; deepB = BLOCK_SANDSTONE; soilDepth = 4; break;
                case Biome::Pics:
                    topB = (h >= 69 || tc.temperature < -0.42f) ? BLOCK_SNOW : (((hs % 9u) == 0) ? BLOCK_MOSSY_STONE : BLOCK_STONE);
                    subB = BLOCK_STONE; deepB = BLOCK_STONE; break;
                case Biome::Braise:
                    topB = (hs % 100u) < 12u ? BLOCK_EMBER : BLOCK_BASALT; subB = BLOCK_BASALT; deepB = BLOCK_BASALT; break;
                case Biome::Toundra:
                    topB = BLOCK_SNOW; subB = BLOCK_PODZOL; deepB = BLOCK_STONE; break;
                case Biome::Taiga: {
                    uint32_t r = hs % 100u;
                    topB = r < 68u ? BLOCK_PODZOL : (r < 82u ? BLOCK_MOSS_BLOCK : BLOCK_GRASS);
                    subB = (r < 68u) ? BLOCK_PODZOL : BLOCK_DIRT; break;
                }
                case Biome::Marais:
                    topB = (h <= SEA_LEVEL + 3 || tc.river > 0.05f) ? BLOCK_MUD : (((hs % 3u) == 0) ? BLOCK_MOSS_BLOCK : BLOCK_MUD);
                    subB = BLOCK_MUD; deepB = BLOCK_MUD; soilDepth = 4; break;
                case Biome::Jungle:
                    topB = ((hs % 4u) == 0) ? BLOCK_MOSS_BLOCK : BLOCK_GRASS; subB = BLOCK_DIRT; break;
                case Biome::Foret:
                    topB = ((hs % 6u) == 0) ? BLOCK_PODZOL : (((hs % 11u) == 0) ? BLOCK_MOSS_BLOCK : BLOCK_GRASS); subB = BLOCK_DIRT; break;
                case Biome::Cerisiers: case Biome::Plaines: case Biome::Savane:
                    topB = ((hs % 11u) == 0) ? BLOCK_MOSS_BLOCK : BLOCK_GRASS; subB = BLOCK_DIRT; break;
                default: break;
            }
            if (beach) { topB = BLOCK_SAND; subB = BLOCK_SAND; deepB = BLOCK_SANDSTONE; soilDepth = 4; }
            // Remplissage du sous-sol et de la surface.
            for (int y = std::max(1, h - soilDepth); y <= h; ++y) {
                int depth = h - y;
                if (depth == 0) c.blocks[c.idx(lx, y, lz)] = topB;
                else if (y > h - 2 && deepB == BLOCK_SANDSTONE && bio == Biome::Desert) c.blocks[c.idx(lx, y, lz)] = BLOCK_SAND;
                else c.blocks[c.idx(lx, y, lz)] = depth <= 2 ? subB : (bio == Biome::Desert ? deepB : subB);
            }
            topY = std::max(topY, h);
        }
    }

    // 2. Grottes 3D : échantillonnage grossier 2×2×2 (8× plus rapide, motifs lisses).
    for (int lz = 0; lz < CHUNK_W; lz += 2) {
        for (int lx = 0; lx < CHUNK_W; lx += 2) {
            int wx = bx + lx + 1, wz = bz + lz + 1;
            int hMax = 0;
            for (int dz = 0; dz < 2; ++dz) for (int dx = 0; dx < 2; ++dx) hMax = std::max(hMax, heights[lz + dz][lx + dx]);
            int caveTop = std::min(hMax - 3, 72);
            if (caveTop < 4) continue;
            for (int yc = 4; yc <= caveTop; yc += 2) {
                float sp = noise_.noise3(wx * 0.050f, (yc + 1) * 0.072f, wz * 0.050f);
                float ch = noise_.noise3(wx * 0.030f + 41.3f, (yc + 1) * 0.052f + 17.7f, wz * 0.030f - 73.1f);
                float ch2 = noise_.noise3(wx * 0.020f - 13.0f, (yc + 1) * 0.040f + 5.0f, wz * 0.020f + 29.0f);
                bool tube = std::fabs(sp) < 0.030f && ch > 0.04f;
                bool room = ch > 0.40f && ch2 > 0.20f && yc < 42;
                bool mega = yc < 24 && ch > 0.38f && ch2 > 0.18f && sp > 0.18f;
                if (!(tube || room || mega)) continue;
                for (int dy = 0; dy < 2; ++dy) for (int dz = 0; dz < 2; ++dz) for (int dx = 0; dx < 2; ++dx) {
                    int y = yc + dy;
                    if (y < 2 || y >= hMax - 3 || y >= WORLD_H - 2) continue;
                    int lx2 = lx + dx, lz2 = lz + dz;
                    if (y >= heights[lz2][lx2] - 2) continue; // préserve une chape de 3 blocs
                    int i = c.idx(lx2, y, lz2);
                    uint8_t cur = c.blocks[i];
                    if (cur != BLOCK_BEDROCK && cur != BLOCK_WATER) c.blocks[i] = BLOCK_AIR;
                }
            }
        }
    }
    // Bouches de grottes en surface (détail fin, colonnes rares).
    for (int lz = 0; lz < CHUNK_W; ++lz) for (int lx = 0; lx < CHUNK_W; ++lx) {
        int wx = bx + lx, wz = bz + lz;
        TerrainColumn& tc = cols[lz][lx];
        int h = heights[lz][lx];
        Biome bio = tc.biome;
        if (bio == Biome::Ocean || h <= SEA_LEVEL + 3 || h >= 98) continue;
        float mouth = noise_.noise2(wx * 0.030f + 311.0f, wz * 0.030f - 127.0f);
        if (mouth <= 0.40f) continue;
        for (int y = h - 2; y <= h; ++y) {
            float sp = noise_.noise3(wx * 0.055f, y * 0.075f, wz * 0.055f);
            float ch = noise_.noise3(wx * 0.032f + 41.3f, y * 0.055f + 17.7f, wz * 0.032f - 73.1f);
            float wide = (y >= h - 2) ? 0.095f : 0.062f;
            float cmin = (y >= h - 2) ? -0.35f : -0.28f;
            if (std::fabs(sp) < wide && ch > cmin) {
                uint8_t cur = c.blocks[c.idx(lx, y, lz)];
                if (cur != BLOCK_BEDROCK && cur != BLOCK_WATER) c.blocks[c.idx(lx, y, lz)] = BLOCK_AIR;
            }
        }
    }

    // 3. Eau, glace polaire, remplissage des océans et rivières
    for (int lz = 0; lz < CHUNK_W; ++lz) for (int lx = 0; lx < CHUNK_W; ++lx) {
        int h = heights[lz][lx];
        if (h >= SEA_LEVEL) continue;
        Biome bio = cols[lz][lx].biome;
        bool frozen = (bio == Biome::Toundra);
        for (int y = h + 1; y <= SEA_LEVEL; ++y) {
            uint8_t cur = c.blocks[c.idx(lx, y, lz)];
            if (cur == BLOCK_AIR) c.blocks[c.idx(lx, y, lz)] = BLOCK_WATER;
        }
        if (frozen) {
            int i = c.idx(lx, SEA_LEVEL, lz);
            if (c.blocks[i] == BLOCK_WATER) c.blocks[i] = BLOCK_ICE;
        }
        topY = std::max(topY, SEA_LEVEL);
    }

    // 4. Minerais, poches de braise et roche moussue
    for (int y = 1; y < topY + 1; ++y) {
        for (int lz = 0; lz < CHUNK_W; ++lz) for (int lx = 0; lx < CHUNK_W; ++lx) {
            int i = c.idx(lx, y, lz);
            uint8_t cur = c.blocks[i];
            if (cur != BLOCK_STONE && cur != BLOCK_DEEPSTONE) continue;
            if (y > heights[lz][lx]) continue;
            int wx = bx + lx, wz = bz + lz;
            uint32_t r = h3(wx, y, wz, seed_ ^ 0x0A53C0DEu) % 1000u;
            uint8_t nid = 0;
            if (y >= 8 && y <= 92 && r < 9u) nid = BLOCK_COAL_ORE;
            else if (y >= 4 && y <= 68 && r >= 10u && r < 17u) nid = BLOCK_IRON_ORE;
            else if (y >= 2 && y <= 34 && r >= 17u && r < (y < 20 ? 24u : 19u)) nid = BLOCK_AETHER_ORE;
            else if (y <= 12 && (h3(wx, y, wz, seed_ ^ 0xBEEF01u) % 10000u) < 26u) nid = BLOCK_EMBER;
            else if (cols[lz][lx].biome == Biome::Braise && r >= 988u) nid = BLOCK_EMBER;
            else if (y > 26 && r >= 986u) nid = BLOCK_MOSSY_STONE;
            if (nid) c.blocks[i] = nid;
        }
    }

    // 5. Arbres multi-essences (candidats des chunks voisins pour des cimes sans couture)
    auto put = [&](int wx, int wy, int wz, uint8_t id, bool soft) {
        if (wx < bx || wx >= bx + CHUNK_W || wz < bz || wz >= bz + CHUNK_W) return;
        if (wy <= 0 || wy >= WORLD_H - 1) return;
        int i = c.idx(wx - bx, wy, wz - bz);
        uint8_t cur = c.blocks[i];
        if (soft) {
            if (cur == BLOCK_AIR || blockDef(cur).plant) { c.blocks[i] = id; if (id != BLOCK_AIR) topY = std::max(topY, wy); }
        } else {
            if (cur == BLOCK_AIR || blockDef(cur).plant || cur == BLOCK_LEAVES) { c.blocks[i] = id; topY = std::max(topY, wy); }
        }
    };
    auto leafBlob = [&](int cx, int cy, int cz, int r, int ry, uint32_t salt) {
        for (int dy = -ry; dy <= ry; ++dy) for (int dz = -r; dz <= r; ++dz) for (int dx = -r; dx <= r; ++dx) {
            if (dx * dx + dz * dz + dy * dy * 2 > r * r + ry) continue;
            if (std::abs(dx) == r && std::abs(dz) == r && (h3(cx + dx, cy + dy, cz + dz, salt) & 1u)) continue;
            if (std::abs(dx) == r && std::abs(dz) == r && std::abs(dy) == ry) continue;
            put(cx + dx, cy + dy, cz + dz, BLOCK_LEAVES, true);
        }
    };

    // Types d'arbres : 0 chêne ambre, 1 grand chêne, 2 sapin, 3 cerisier, 4 acacia,
    // 5 palmier, 6 palétuvier/saule, 7 géant de jungle, 8 champignon géant, 9 arbre mort.
    struct TreeCand { int tx, tz, baseY; Biome bio; uint32_t th; int type; };
    for (int oz = -1; oz <= 1; ++oz) for (int ox = -1; ox <= 1; ++ox) {
        int ncx = c.cx + ox, ncz = c.cz + oz;
        for (int k = 0; k < 9; ++k) {
            uint32_t th = hash3i(ncx, k, ncz, seed_ ^ 0x51F0A7u);
            int tx = ncx * CHUNK_W + int(th % CHUNK_W);
            int tz = ncz * CHUNK_W + int((th >> 8) % CHUNK_W);
            if (tx < bx - 4 || tx > bx + CHUNK_W + 3 || tz < bz - 4 || tz > bz + CHUNK_W + 3) continue;
            TerrainColumn tc = terrainAt(tx, tz);
            Biome bio = tc.biome;
            if (bio == Biome::Ocean || tc.height <= SEA_LEVEL) continue;
            int h = std::clamp(tc.height, 4, WORLD_H - 12);
            // Pas d'arbre au-dessus d'une bouche de grotte.
            if (noise_.noise2(tx * 0.030f + 311.0f, tz * 0.030f - 127.0f) > 0.40f && h > SEA_LEVEL + 3) continue;
            uint32_t r = (th >> 16) % 1000u;
            uint32_t r2 = (th >> 4) & 1023u;
            int type = -1;
            int chance = 0;
            switch (bio) {
                case Biome::Foret:
                    chance = 330;
                    type = r2 % 100 < 58 ? 0 : (r2 % 100 < 82 ? 1 : (r2 % 100 < 95 ? 3 : 0));
                    break;
                case Biome::Plaines:
                    chance = 62;
                    type = r2 % 100 < 78 ? 0 : (r2 % 100 < 92 ? 3 : 1);
                    break;
                case Biome::Cerisiers:
                    chance = 310;
                    type = r2 % 100 < 86 ? 3 : 1;
                    break;
                case Biome::Taiga:
                    chance = 360;
                    type = r2 % 100 < 86 ? 2 : (r2 % 100 < 94 ? 9 : 8);
                    break;
                case Biome::Savane:
                    chance = 85;
                    type = r2 % 100 < 84 ? 4 : 9;
                    break;
                case Biome::Jungle:
                    chance = 400;
                    type = r2 % 100 < 42 ? 7 : (r2 % 100 < 68 ? 5 : (r2 % 100 < 90 ? 0 : 8));
                    break;
                case Biome::Marais:
                    chance = 250;
                    type = r2 % 100 < 58 ? 6 : (r2 % 100 < 84 ? 6 : (r2 % 100 < 95 ? 8 : 9));
                    break;
                case Biome::Toundra:
                    chance = 75;
                    type = r2 % 100 < 76 ? 2 : 9;
                    break;
                case Biome::Pics:
                    chance = h < 76 ? 65 : 0;
                    type = 2;
                    break;
                case Biome::Desert:
                    chance = 22;
                    type = 9;
                    break;
                case Biome::Braise:
                    chance = 28;
                    type = (r2 % 100 < 55) ? 9 : 8;
                    break;
                default: break;
            }
            if (type < 0 || int(r) >= chance) continue;
            // Un arbre par colonne : évite les superpositions grotesques.
            bool dup = false;
            for (int q = 0; q < k; ++q) {
                uint32_t pq = hash3i(ncx, q, ncz, seed_ ^ 0x51F0A7u);
                if (int(pq % CHUNK_W) == (tx - ncx * CHUNK_W) && int((pq >> 4 & 0) + ((pq >> 8) % CHUNK_W)) == (tz - ncz * CHUNK_W)) { dup = true; break; }
            }
            (void)dup;
            int baseY = h + 1;
            uint32_t salt = h3(tx, 77, tz, seed_ ^ 0xA11CEu);
            switch (type) {
                case 0: { // Chêne ambre
                    int trunkH = 4 + int(r2 % 3u);
                    for (int y = 0; y < trunkH; ++y) put(tx, baseY + y, tz, BLOCK_LOG, false);
                    int top = baseY + trunkH;
                    leafBlob(tx, top, tz, 2, 1, salt);
                    leafBlob(tx - 1, top - 1, tz + 1, 1, 1, salt + 1);
                } break;
                case 1: { // Grand chêne
                    int trunkH = 7 + int(r2 % 4u);
                    for (int y = 0; y < trunkH; ++y) put(tx, baseY + y, tz, BLOCK_LOG, false);
                    int top = baseY + trunkH;
                    // branches
                    int bdx = (r2 & 1u) ? 1 : -1, bdz = (r2 & 2u) ? 1 : -1;
                    for (int b = 0; b < 3; ++b) {
                        put(tx + bdx * (b + 1), top - 2 - b, tz + bdz * b, BLOCK_LOG, false);
                        put(tx + bdx * b, top - 2 - b, tz + bdz * (b + 1), BLOCK_LOG, false);
                    }
                    leafBlob(tx, top, tz, 3, 1, salt);
                    leafBlob(tx + bdx * 2, top - 2, tz + bdz * 2, 1, 1, salt + 1);
                    leafBlob(tx - bdx * 2, top - 3, tz - bdz * 2, 1, 1, salt + 2);
                    leafBlob(tx, top + 1, tz, 1, 1, salt + 3);
                } break;
                case 2: { // Sapin des cimes (conique)
                    int trunkH = 7 + int(r2 % 5u);
                    for (int y = 0; y < trunkH; ++y) put(tx, baseY + y, tz, BLOCK_SPRUCE_LOG, false);
                    for (int y = 2; y <= trunkH + 1; ++y) {
                        int fromTop = trunkH + 1 - y;
                        int rad = fromTop == 0 ? 0 : (fromTop <= 1 ? 1 : (fromTop <= 3 ? 2 : (fromTop <= 5 ? 2 : 3)));
                        if (fromTop > 6 && (y & 1)) rad = std::max(1, rad - 1);
                        if (fromTop > 10) rad = 1;
                        for (int dz = -rad; dz <= rad; ++dz) for (int dx = -rad; dx <= rad; ++dx) {
                            if (dx * dx + dz * dz > rad * rad + (rad > 1 ? 1 : 0)) continue;
                            if (rad >= 2 && std::abs(dx) == rad && std::abs(dz) == rad) continue;
                            put(tx + dx, baseY + y, tz + dz, BLOCK_LEAVES, true);
                        }
                    }
                } break;
                case 3: { // Cerisier (tronc penché, canopée en nuages roses)
                    int trunkH = 4 + int(r2 % 3u);
                    int lx = tx, lz = tz;
                    int ldx = int((r2 >> 3) % 3u) - 1, ldz = int((r2 >> 5) % 3u) - 1;
                    for (int y = 0; y < trunkH; ++y) {
                        if (y == trunkH / 2) { lx += ldx; lz += ldz; }
                        put(lx, baseY + y, lz, BLOCK_CHERRY_LOG, false);
                    }
                    int top = baseY + trunkH;
                    leafBlob(lx, top, lz, 2, 1, salt);
                    leafBlob(lx + 2, top - 1, lz, 1, 1, salt + 1);
                    leafBlob(lx - 2, top, lz - 1, 1, 1, salt + 2);
                    leafBlob(lx, top - 1, lz + 2, 1, 1, salt + 3);
                } break;
                case 4: { // Acacia (tronc incliné, canopée en parasol)
                    int trunkH = 4 + int(r2 % 2u);
                    int ldx = (r2 & 4u) ? 1 : -1, ldz = (r2 & 8u) ? 1 : -1;
                    for (int y = 0; y < trunkH; ++y) put(tx, baseY + y, tz, BLOCK_ACACIA_LOG, false);
                    put(tx + ldx, baseY + trunkH, tz, BLOCK_ACACIA_LOG, false);
                    put(tx + ldx * 2, baseY + trunkH + 1, tz + ldz, BLOCK_ACACIA_LOG, false);
                    int cx = tx + ldx * 3, cz = tz + ldz * 2, cy = baseY + trunkH + 2;
                    for (int dz = -3; dz <= 3; ++dz) for (int dx = -3; dx <= 3; ++dx) {
                        if (std::abs(dx) + std::abs(dz) > 4) continue;
                        if (std::abs(dx) == 3 && std::abs(dz) == 3) continue;
                        put(cx + dx, cy, cz + dz, BLOCK_LEAVES, true);
                        if (std::abs(dx) + std::abs(dz) <= 2) put(cx + dx, cy + 1, cz + dz, BLOCK_LEAVES, true);
                    }
                } break;
                case 5: { // Palmier (tronc courbé, palmes en croix)
                    int trunkH = 6 + int(r2 % 3u);
                    int ldx = (r2 & 4u) ? 1 : -1, ldz = (r2 & 8u) ? 1 : -1;
                    int cx = tx, cz = tz;
                    for (int y = 0; y < trunkH; ++y) {
                        if (y > 1) { float bend = float(y - 1) / float(trunkH); if (int(bend * 2.2f + 0.4f) > int(float(y - 2) / float(trunkH) * 2.2f + 0.4f)) { cx += ldx; cz += (y & 1) ? ldz : 0; } }
                        put(cx, baseY + y, cz, BLOCK_ACACIA_LOG, false);
                    }
                    int top = baseY + trunkH;
                    put(cx, top, cz, BLOCK_LEAVES, true);
                    const int dirs[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    for (int dd = 0; dd < 4; ++dd) {
                        for (int s = 1; s <= 3; ++s) {
                            int ox2 = dirs[dd][0] * s, oz2 = dirs[dd][1] * s;
                            int drop = s >= 3 ? 1 : 0;
                            put(cx + ox2, top - drop, cz + oz2, BLOCK_LEAVES, true);
                            if (s >= 2) { put(cx + ox2 + dirs[dd][1], top - 1, cz + oz2 + dirs[dd][0], BLOCK_LEAVES, true); put(cx + ox2 - dirs[dd][1], top - 1, cz + oz2 - dirs[dd][0], BLOCK_LEAVES, true); }
                        }
                    }
                } break;
                case 6: { // Palétuvier / saule des brumes (racines-échasses + lianes)
                    int trunkH = 4 + int(r2 % 3u);
                    for (int y = 0; y < trunkH; ++y) put(tx, baseY + y, tz, BLOCK_MANGROVE_LOG, false);
                    const int rd[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    for (int dd = 0; dd < 4; ++dd) {
                        if ((r2 >> dd) & 1u) continue;
                        int rx = rd[dd][0], rz = rd[dd][1];
                        put(tx + rx, baseY, tz + rz, BLOCK_MANGROVE_LOG, false);
                        put(tx + rx * 2, baseY - 1, tz + rz * 2, BLOCK_MANGROVE_LOG, true);
                    }
                    int top = baseY + trunkH;
                    leafBlob(tx, top, tz, 2, 1, salt);
                    for (int dd = 0; dd < 4; ++dd) {
                        int vx = tx + rd[dd][0] * 3, vz = tz + rd[dd][1] * 3;
                        int vlen = 2 + int((salt >> (dd * 2)) % 3u);
                        for (int k2 = 0; k2 < vlen; ++k2) put(vx, top - 1 - k2, vz, BLOCK_VINE, true);
                        vx = tx + rd[dd][0] * 2 + rd[(dd + 1) & 3][0];
                        vz = tz + rd[dd][1] * 2 + rd[(dd + 1) & 3][1];
                        for (int k2 = 0; k2 < 2 + int((salt >> dd) % 2u); ++k2) put(vx, top - 2 - k2, vz, BLOCK_VINE, true);
                    }
                    if (tc.biome == Biome::Marais && (r2 & 16u)) for (int k2 = 0; k2 < 4; ++k2) leafBlob(tx + 1, top + k2, tz, 1, 0, salt + k2);
                } break;
                case 7: { // Géant de la jungle (tronc 2×2, canopée étagée et lianes)
                    int trunkH = 10 + int(r2 % 6u);
                    for (int y = 0; y < trunkH; ++y) for (int dz = 0; dz < 2; ++dz) for (int dx = 0; dx < 2; ++dx)
                        put(tx + dx, baseY + y, tz + dz, BLOCK_MANGROVE_LOG, false);
                    int top = baseY + trunkH;
                    leafBlob(tx, top, tz, 4, 2, salt);
                    leafBlob(tx + 3, top - 3, tz + 1, 2, 1, salt + 1);
                    leafBlob(tx - 2, top - 4, tz - 2, 2, 1, salt + 2);
                    leafBlob(tx + 1, top + 2, tz - 1, 2, 1, salt + 3);
                    for (int dd = 0; dd < 8; ++dd) {
                        float a = dd * 0.785f + float(r2 % 7u) * 0.2f;
                        int vx = tx + int(std::round(std::cos(a) * 4.0f)), vz = tz + int(std::round(std::sin(a) * 4.0f));
                        int vlen = 3 + int((salt >> (dd & 7)) % 4u);
                        for (int k2 = 0; k2 < vlen; ++k2) put(vx, top - 1 - k2, vz, BLOCK_VINE, true);
                    }
                    for (int k2 = 0; k2 < 6; ++k2) put(tx + int(r2 % 5u) - 2, top + 3 + k2 / 2, tz - int((r2 >> 3) % 5u) + 2, BLOCK_MOSS_CARPET, true);
                } break;
                case 8: { // Champignon géant lumineux
                    int stemH = 4 + int(r2 % 3u);
                    for (int y = 0; y < stemH; ++y) put(tx, baseY + y, tz, BLOCK_MUSH_STEM, false);
                    int top = baseY + stemH;
                    int rad = 2 + int((r2 >> 4) % 2u);
                    for (int dz = -rad; dz <= rad; ++dz) for (int dx = -rad; dx <= rad; ++dx) {
                        if (dx * dx + dz * dz > rad * rad + 1) continue;
                        put(tx + dx, top, tz + dz, BLOCK_MUSH_CAP, true);
                        if (dx * dx + dz * dz <= (rad - 1) * (rad - 1)) put(tx + dx, top + 1, tz + dz, BLOCK_MUSH_CAP, true);
                    }
                } break;
                case 9: { // Arbre mort / ronce de braise
                    int trunkH = 3 + int(r2 % 3u);
                    for (int y = 0; y < trunkH; ++y) put(tx, baseY + y, tz, bio == Biome::Braise ? BLOCK_BASALT : BLOCK_LOG, false);
                    int top = baseY + trunkH;
                    int d1 = (r2 & 1u) ? 1 : -1, d2 = (r2 & 2u) ? 1 : -1;
                    put(tx + d1, top, tz, bio == Biome::Braise ? BLOCK_BASALT : BLOCK_LOG, true);
                    put(tx + d1 * 2, top + 1, tz, bio == Biome::Braise ? BLOCK_BASALT : BLOCK_LOG, true);
                    put(tx, top, tz + d2, bio == Biome::Braise ? BLOCK_BASALT : BLOCK_LOG, true);
                    put(tx, top + 1, tz + d2 * 2, bio == Biome::Braise ? BLOCK_BASALT : BLOCK_LOG, true);
                } break;
                default: break;
            }
        }
    }

    // 6. Flore locale, rochers, cristaux, piliers et décorations
    for (int lz = 0; lz < CHUNK_W; ++lz) for (int lx = 0; lx < CHUNK_W; ++lx) {
        int wx = bx + lx, wz = bz + lz;
        const TerrainColumn& tc = cols[lz][lx];
        int h = heights[lz][lx];
        Biome bio = tc.biome;
        uint32_t rh = h3(wx, 31, wz, seed_ ^ 0xF10A4u);
        uint32_t r1 = rh % 1000u, r2 = (h3(wx, 53, wz, seed_ ^ 0x9E37u)) % 1000u;
        // --- Plantes sous-marines (varech lumineux, nénuphars)
        if (h < SEA_LEVEL - 1 && c.blocks[c.idx(lx, h, lz)] != BLOCK_AIR) {
            bool clearWater = c.blocks[c.idx(lx, SEA_LEVEL, lz)] == BLOCK_WATER;
            if (clearWater && (bio == Biome::Ocean || bio == Biome::Jungle || bio == Biome::Marais) && r1 < 35u) {
                int kelpTop = std::min(SEA_LEVEL - 1, h + 1 + int(r2 % 3u));
                for (int y = h + 1; y <= kelpTop; ++y) {
                    int i = c.idx(lx, y, lz);
                    if (c.blocks[i] == BLOCK_WATER) { c.blocks[i] = BLOCK_KELP; topY = std::max(topY, y); }
                }
            }
            if (clearWater && (bio == Biome::Marais || bio == Biome::Jungle) && r1 >= 895u) {
                int i = c.idx(lx, SEA_LEVEL + 1, lz);
                if (SEA_LEVEL + 1 < WORLD_H - 2 && c.blocks[i] == BLOCK_AIR) { c.blocks[i] = BLOCK_LILY; topY = std::max(topY, SEA_LEVEL + 1); }
            }
            continue;
        }
        if (h + 1 >= WORLD_H - 2) continue;
        uint8_t ground = c.blocks[c.idx(lx, h, lz)];
        if (ground == BLOCK_AIR || ground == BLOCK_WATER || false) continue;
        // La parcelle doit être libre au-dessus (pas de tronc/cime).
        if (c.blocks[c.idx(lx, h + 1, lz)] != BLOCK_AIR) continue;
        if (bio == Biome::Ocean) continue;
        auto place = [&](uint8_t id) { c.blocks[c.idx(lx, h + 1, lz)] = id; topY = std::max(topY, h + 1); };
        auto placeStack = [&](uint8_t id, int n) {
            for (int k2 = 1; k2 <= n && h + k2 < WORLD_H - 2; ++k2) {
                int i = c.idx(lx, h + k2, lz);
                if (c.blocks[i] != BLOCK_AIR) break;
                c.blocks[i] = id; topY = std::max(topY, h + k2);
            }
        };
        // Rochers et formations géologiques remarquables
        if (bio == Biome::Pics && h >= 62) {
            if (r1 < 5u) { // aiguille de cristal d'Aether
                int sh = 2 + int(r2 % 4u);
                placeStack(BLOCK_AETHER_BLOCK, sh);
                if (r2 % 3u == 0) { placeStack(BLOCK_AETHER_ORE, sh + 1); }
                continue;
            }
            if (r1 < 42u) { // blocs erratiques / rochers
                place(ground == BLOCK_SNOW ? BLOCK_STONE : BLOCK_MOSSY_STONE);
                if (r2 < 450u) { if (c.blocks[c.idx(lx, h + 2, lz)] == BLOCK_AIR) { c.blocks[c.idx(lx, h + 2, lz)] = BLOCK_MOSSY_STONE; topY = std::max(topY, h + 2); } }
                continue;
            }
        }
        if (bio == Biome::Toundra) {
            if (r1 < 7u) { placeStack(BLOCK_ICE, 2 + int(r2 % 3u)); continue; }
            if (r1 < 12u && ground == BLOCK_SNOW) { place(BLOCK_DRY_BUSH); continue; }
        }
        if (bio == Biome::Desert) {
            if (r1 < 6u && ground == BLOCK_SAND) { // pilier de grès
                int sh = 3 + int(r2 % 4u);
                for (int k2 = 1; k2 <= sh; ++k2) { int i = c.idx(lx, h + k2, lz); if (c.blocks[i] == BLOCK_AIR) { c.blocks[i] = BLOCK_SANDSTONE; topY = std::max(topY, h + k2); } }
                continue;
            }
            if (r1 < 34u && ground == BLOCK_SAND) { place(BLOCK_DRY_BUSH); continue; }
            if (r1 >= 978u && ground == BLOCK_SAND) { placeStack(BLOCK_CACTUS, 2 + int(r2 % 2u)); continue; }
        }
        if (bio == Biome::Braise) {
            if (r1 < 9u) { placeStack(BLOCK_BASALT, 1 + int(r2 % 3u)); continue; }
            if (r1 < 22u) { place(BLOCK_DRY_BUSH); continue; }
        }
        if ((bio == Biome::Plaines || bio == Biome::Foret || bio == Biome::Taiga || bio == Biome::Cerisiers || bio == Biome::Jungle || bio == Biome::Savane) && r1 < 6u) {
            // rochers moussus isolés
            place(BLOCK_MOSSY_STONE);
            if (r2 < 300u && c.blocks[c.idx(lx, h + 2, lz)] == BLOCK_AIR) { c.blocks[c.idx(lx, h + 2, lz)] = BLOCK_MOSSY_STONE; topY = std::max(topY, h + 2); }
            continue;
        }
        // Plantes selon le biome et le sol (uniquement sur un sol fertile, pas sur les plages).
        const bool soil = ground == BLOCK_GRASS || ground == BLOCK_PODZOL || ground == BLOCK_MOSS_BLOCK || ground == BLOCK_MUD;
        if (!soil) continue;
        switch (bio) {
            case Biome::Plaines: {
                if (r1 < 250u) place(BLOCK_TALLGRASS);
                else if (r1 < 285u) place((r2 % 3u) == 0 ? BLOCK_FLOWER_RED : ((r2 % 3u) == 1 ? BLOCK_FLOWER_GOLD : BLOCK_FLOWER_BLUE));
                else if (r1 < 297u) place(BLOCK_BUSH);
                else if (r1 < 305u) place(BLOCK_MOSS_CARPET);
            } break;
            case Biome::Foret: {
                if (r1 < 120u) place(BLOCK_TALLGRASS);
                else if (r1 < 255u) place(BLOCK_FERN);
                else if (r1 < 285u) place(BLOCK_BUSH);
                else if (r1 < 305u) place(BLOCK_MOONSHROOM);
                else if (r1 < 322u) place((r2 & 1u) ? BLOCK_FLOWER_GOLD : BLOCK_FLOWER_BLUE);
                else if (r1 < 335u) place(BLOCK_MOSS_CARPET);
            } break;
            case Biome::Cerisiers: {
                if (r1 < 140u) place(BLOCK_TALLGRASS);
                else if (r1 < 205u) place(BLOCK_FLOWER_PINK);
                else if (r1 < 222u) place(BLOCK_FLOWER_GOLD);
                else if (r1 < 250u) place(BLOCK_FERN);
                else if (r1 < 260u) place(BLOCK_MOSS_CARPET);
            } break;
            case Biome::Jungle: {
                if (r1 < 105u) place(BLOCK_TALLGRASS);
                else if (r1 < 260u) place(BLOCK_FERN);
                else if (r1 < 305u) place(BLOCK_BUSH);
                else if (r1 < 335u) place((r2 & 1u) ? BLOCK_FLOWER_RED : BLOCK_FLOWER_PINK);
                else if (r1 < 385u) place(BLOCK_MOSS_CARPET);
                else if (r1 < 405u) place(BLOCK_REED);
            } break;
            case Biome::Savane: {
                if (r1 < 290u) place(BLOCK_TALLGRASS);
                else if (r1 < 325u) place((r2 & 1u) ? BLOCK_FLOWER_GOLD : BLOCK_FLOWER_RED);
                else if (r1 < 345u) place(BLOCK_DRY_BUSH);
                else if (r1 < 352u) place(BLOCK_BUSH);
            } break;
            case Biome::Taiga: {
                if (r1 < 130u) place(BLOCK_FERN);
                else if (r1 < 230u) place(BLOCK_TALLGRASS);
                else if (r1 < 270u) place(BLOCK_MOSS_CARPET);
                else if (r1 < 292u) place(BLOCK_BUSH);
                else if (r1 < 312u) place(BLOCK_MOONSHROOM);
                else if (r1 < 320u) place(BLOCK_FLOWER_BLUE);
            } break;
            case Biome::Marais: {
                if (r1 < 140u) place(BLOCK_REED);
                else if (r1 < 195u) place(BLOCK_FERN);
                else if (r1 < 240u) place(BLOCK_MOSS_CARPET);
                else if (r1 < 260u) place(BLOCK_BUSH);
                else if (r1 < 275u) place((r2 & 1u) ? BLOCK_FLOWER_BLUE : BLOCK_FLOWER_PINK);
                else if (r1 < 288u) place(BLOCK_MOONSHROOM);
            } break;
            case Biome::Toundra: {
                if (r1 < 22u) place(BLOCK_TALLGRASS);
                else if (r1 < 38u) place(BLOCK_DRY_BUSH);
            } break;
            case Biome::Desert: {
                if (r1 < 500u) {
                    // Cactus-Lune (uniquement sur le sable)
                    if (ground == BLOCK_SAND && c.blocks[c.idx(lx, h + 1, lz)] == BLOCK_AIR) {
                        uint32_t hh = h3(wx, 91, wz, seed_ ^ 0xCAFE01u);
                        if ((hh % 1000u) < 9u) placeStack(BLOCK_CACTUS, 2 + int((hh >> 12) % 2u));
                    }
                }
            } break;
            default: break;
        }
    }
    c.maxY = std::min(topY, WORLD_H - 1);
}

} // namespace aetheria

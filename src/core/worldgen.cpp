#include "world.hpp"
#include <algorithm>
#include <cmath>

namespace aetheria {

const char* biomeName(Biome b) {
    switch (b) {
        case Biome::Ocean: return "Océan de Sève";
        case Biome::Plaines: return "Plaines d'Émeraude";
        case Biome::Foret: return "Forêt d'Ambre";
        case Biome::Desert: return "Désert de Cuivre";
        case Biome::Pics: return "Pics de Givre";
        case Biome::Braise: return "Bassins de Braise";
        default: return "Inconnu";
    }
}

TerrainColumn World::terrainAt(int wx, int wz) const {
    TerrainColumn out;
    float fx = float(wx), fz = float(wz);
    float cont = noise_.fbm2(fx * 0.0020f, fz * 0.0020f, 5) * 1.9f;
    float ridge = noise_.ridged2(fx * 0.0042f + 50.0f, fz * 0.0042f - 30.0f, 4);
    float detail = noise_.fbm2(fx * 0.021f, fz * 0.021f, 3) * 1.6f;
    float temp = noise_.fbm2(fx * 0.0013f + 300.0f, fz * 0.0013f + 700.0f, 3) * 2.4f;
    float hum = noise_.fbm2(fx * 0.0015f - 500.0f, fz * 0.0015f + 200.0f, 3) * 2.4f;
    out.temperature = temp; out.humidity = hum; out.continental = cont;

    float height;
    if (cont < -0.14f) {
        height = 38.0f + (cont + 0.14f) * 52.0f + detail * 3.0f;
        height = clampf(height, 14.0f, 37.0f);
    } else {
        float land = smoothstepf(-0.14f, 0.26f, cont);
        float base = 38.0f + land * 8.5f + detail * 4.2f;
        // Chaînes de montagnes : plus fréquentes et plus hautes, avec crêtes secondaires acérées.
        float rangeMask = smoothstepf(-0.04f, 0.36f, cont);
        float ridgeMask = smoothstepf(0.20f, 0.70f, ridge);
        float mountain = rangeMask * ridgeMask;
        float crags = noise_.ridged2(fx * 0.011f + 13.0f, fz * 0.011f + 7.0f, 3);
        base += mountain * 44.0f;
        base += mountain * smoothstepf(0.30f, 0.88f, crags) * 9.0f;
        base += noise_.fbm2(fx * 0.008f + 80.0f, fz * 0.008f - 20.0f, 4) * 6.0f * smoothstepf(0.05f, 0.55f, ridge + land * 0.35f);
        height = clampf(base, 8.0f, float(WORLD_H - 7));
    }
    out.height = int(std::floor(height));

    if (out.height <= SEA_LEVEL + 1 && cont < -0.035f) out.biome = Biome::Ocean;
    else if (out.height >= 60 || temp < -0.52f) out.biome = Biome::Pics;
    else if (temp > 0.30f && hum < -0.36f && cont > 0.02f) out.biome = Biome::Braise;
    else if (temp > 0.24f && hum < 0.04f) out.biome = Biome::Desert;
    else if (hum > 0.07f) out.biome = Biome::Foret;
    else out.biome = Biome::Plaines;
    return out;
}

namespace {
inline uint32_t h3(int x, int y, int z, uint32_t seed) { return hash3i(x, y, z, seed); }
}

bool World::surfaceCaveOpening(int wx, int wz) const {
    TerrainColumn tc = terrainAt(wx, wz);
    if (tc.biome == Biome::Ocean || tc.height <= SEA_LEVEL + 3 || tc.height >= 78) return false;
    float mouth = noise_.noise2(wx * 0.030f + 311.0f, wz * 0.030f - 127.0f);
    if (mouth <= 0.42f) return false;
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

void World::generateChunk(Chunk& c) {
    c.blocks.fill(0);
    const int bx = c.cx * CHUNK_W, bz = c.cz * CHUNK_W;
    TerrainColumn cols[CHUNK_W][CHUNK_W];
    int heights[CHUNK_W][CHUNK_W];

    // 1. Colonnes de terrain + eau
    for (int lz = 0; lz < CHUNK_W; ++lz) {
        for (int lx = 0; lx < CHUNK_W; ++lx) {
            int wx = bx + lx, wz = bz + lz;
            TerrainColumn tc = terrainAt(wx, wz);
            cols[lz][lx] = tc;
            int h = std::clamp(tc.height, 6, WORLD_H - 6);
            heights[lz][lx] = h;
            c.blocks[c.idx(lx, 0, lz)] = BLOCK_BEDROCK;
            uint32_t hcol = h3(wx, 0, wz, seed_ ^ 0x1B0D3A11u);
            if ((hcol & 7u) == 0) c.blocks[c.idx(lx, 1, lz)] = BLOCK_BEDROCK;
            Biome bio = tc.biome;
            for (int y = 1; y <= h; ++y) {
                uint8_t id = (y < 18) ? BLOCK_DEEPSTONE : BLOCK_STONE;
                int depth = h - y;
                if (y == h) {
                    switch (bio) {
                        case Biome::Ocean:
                            id = (h >= SEA_LEVEL - 6) ? BLOCK_SAND : ((hcol & 3u) == 0 ? BLOCK_GRAVEL : BLOCK_SAND);
                            break;
                        case Biome::Plaines: case Biome::Foret: id = BLOCK_GRASS; break;
                        case Biome::Desert: id = BLOCK_SAND; break;
                        case Biome::Pics: id = (h >= 61 || tc.temperature < -0.62f) ? BLOCK_SNOW : BLOCK_STONE; break;
                        case Biome::Braise: { uint32_t hb = h3(wx, h, wz, seed_ ^ 0xB4A15E); id = ((hb % 100u) < 12u) ? BLOCK_EMBER : BLOCK_BASALT; break; }
                        default: id = BLOCK_GRASS; break;
                    }
                } else if (depth <= 3) {
                    switch (bio) {
                        case Biome::Ocean: id = (depth <= 2 || h < SEA_LEVEL - 8) ? (depth == 1 && h < SEA_LEVEL - 9 ? BLOCK_GRAVEL : BLOCK_SAND) : BLOCK_STONE; break;
                        case Biome::Plaines: case Biome::Foret: id = BLOCK_DIRT; break;
                        case Biome::Desert: id = BLOCK_SANDSTONE; break;
                        case Biome::Pics: id = BLOCK_STONE; break;
                        case Biome::Braise: id = BLOCK_BASALT; break;
                        default: id = BLOCK_DIRT; break;
                    }
                }
                c.blocks[c.idx(lx, y, lz)] = id;
            }
            // eau statique jusqu'au niveau de la mer
            if (h < SEA_LEVEL) {
                for (int y = h + 1; y <= SEA_LEVEL; ++y) c.blocks[c.idx(lx, y, lz)] = BLOCK_WATER;
            }
            // neige sur les pics élevés
            if (bio == Biome::Pics && h >= 58 && h < WORLD_H - 6 && c.blocks[c.idx(lx, h, lz)] != BLOCK_WATER) {
                c.blocks[c.idx(lx, h, lz)] = BLOCK_SNOW;
            }
        }
    }

    // 2. Grottes (tunnels spaghetti + cavernes) et bouches éventuelles en surface
    for (int lz = 0; lz < CHUNK_W; ++lz) {
        for (int lx = 0; lx < CHUNK_W; ++lx) {
            int wx = bx + lx, wz = bz + lz;
            int h = heights[lz][lx];
            Biome colBiome = cols[lz][lx].biome;
            float mouth = noise_.noise2(wx * 0.030f + 311.0f, wz * 0.030f - 127.0f);
            bool mouthCol = mouth > 0.42f && h > SEA_LEVEL + 3 && h < 78 && colBiome != Biome::Ocean;
            int caveTop = std::min(h - (mouthCol ? 0 : 3), mouthCol ? h : 72);
            if (caveTop < 3) continue;
            for (int y = 2; y <= caveTop; ++y) {
                float sp = noise_.noise3(wx * 0.055f, y * 0.075f, wz * 0.055f);
                float ch = noise_.noise3(wx * 0.032f + 41.3f, y * 0.055f + 17.7f, wz * 0.032f - 73.1f);
                float ch2 = noise_.noise3(wx * 0.021f - 13.0f, y * 0.04f + 5.0f, wz * 0.021f + 29.0f);
                bool nearTop = mouthCol && y >= h - 2;
                float wide = nearTop ? 0.095f : 0.062f;
                float cmin = nearTop ? -0.35f : -0.28f;
                bool tube = std::fabs(sp) < wide && ch > cmin;
                bool room = ch > 0.30f && ch2 > 0.08f && y < std::min(caveTop, 42);
                if (tube || room) {
                    int i = c.idx(lx, y, lz);
                    uint8_t cur = c.blocks[i];
                    if (cur != BLOCK_BEDROCK && cur != BLOCK_WATER) c.blocks[i] = BLOCK_AIR;
                }
            }
        }
    }

    // 3. Minerais & poches de braise
    for (int y = 1; y < WORLD_H; ++y) {
        for (int lz = 0; lz < CHUNK_W; ++lz) {
            for (int lx = 0; lx < CHUNK_W; ++lx) {
                int i = c.idx(lx, y, lz);
                uint8_t cur = c.blocks[i];
                if (cur != BLOCK_STONE && cur != BLOCK_DEEPSTONE) continue;
                int wx = bx + lx, wz = bz + lz;
                uint32_t r = h3(wx, y, wz, seed_ ^ 0x0A53C0DEu) % 1000u;
                uint8_t nid = 0;
                if (y >= 8 && y <= 58 && r < 9u) nid = BLOCK_COAL_ORE;
                else if (y >= 4 && y <= 42 && r >= 10u && r < 16u) nid = BLOCK_IRON_ORE;
                else if (y >= 2 && y <= 28 && r >= 17u && r < (y < 18 ? 23u : 19u)) nid = BLOCK_AETHER_ORE;
                else if (y <= 11 && (h3(wx, y, wz, seed_ ^ 0xBEEF01u) % 10000u) < 22u) nid = BLOCK_EMBER;
                else if (y <= 5 && cols[lz][lx].biome == Biome::Braise && r >= 990u) nid = BLOCK_EMBER;
                if (nid) c.blocks[i] = nid;
            }
        }
    }

    auto putInChunk = [&](int wx, int wy, int wz, uint8_t id, bool leaf) {
        if (wx < bx || wx >= bx + CHUNK_W || wz < bz || wz >= bz + CHUNK_W) return;
        if (wy <= 0 || wy >= WORLD_H - 1) return;
        int i = c.idx(wx - bx, wy, wz - bz);
        uint8_t cur = c.blocks[i];
        if (leaf) {
            if (cur == BLOCK_AIR || blockDef(cur).plant) c.blocks[i] = id;
        } else {
            if (cur == BLOCK_AIR || blockDef(cur).plant || cur == BLOCK_LEAVES) c.blocks[i] = id;
        }
    };

    // 4. Cactus dans le désert
    for (int lz = 0; lz < CHUNK_W; ++lz) for (int lx = 0; lx < CHUNK_W; ++lx) {
        if (cols[lz][lx].biome != Biome::Desert) continue;
        int wx = bx + lx, wz = bz + lz;
        uint32_t hh = h3(wx, 91, wz, seed_ ^ 0xCAFE01u);
        if ((hh % 1000u) < 14u) {
            int h = heights[lz][lx];
            if (c.blocks[c.idx(lx, h, lz)] != BLOCK_SAND) continue; // évite un cactus flottant au-dessus d'une bouche de grotte
            int ch = 2 + int((hh >> 12) % 2u);
            for (int k = 1; k <= ch && h + k < WORLD_H - 2; ++k) putInChunk(wx, h + k, wz, BLOCK_CACTUS, false);
        }
    }

    // 5. Arbres (candidats des 9 chunks voisins pour que les cimes traversent les frontières)
    for (int oz = -1; oz <= 1; ++oz) {
        for (int ox = -1; ox <= 1; ++ox) {
            int ncx = c.cx + ox, ncz = c.cz + oz;
            for (int k = 0; k < 6; ++k) {
                uint32_t th = hash3i(ncx, k, ncz, seed_ ^ 0x51F0A7u);
                int tx = ncx * CHUNK_W + 2 + int(th % 12u);
                int tz = ncz * CHUNK_W + 2 + int((th >> 8) % 12u);
                if (tx < bx - 3 || tx > bx + 18 || tz < bz - 3 || tz > bz + 18) continue;
                TerrainColumn tc = terrainAt(tx, tz);
                if (tc.biome != Biome::Foret && tc.biome != Biome::Plaines) continue;
                if (tc.biome == Biome::Foret && k >= 5) continue;
                if (tc.biome == Biome::Plaines && k >= 2) continue;
                // Pas d'arbre au-dessus d'une bouche de grotte (surface éventrée).
                if (noise_.noise2(tx * 0.030f + 311.0f, tz * 0.030f - 127.0f) > 0.42f && tc.height > SEA_LEVEL + 3) continue;
                int h = std::clamp(tc.height, 6, WORLD_H - 10);
                int baseY = h + 1;
                int trunkH = 4 + int((th >> 16) % 3u);
                int topY = baseY + trunkH - 1;
                for (int y = baseY; y <= topY; ++y) putInChunk(tx, y, tz, BLOCK_LOG, false);
                for (int dy = -1; dy <= 2; ++dy) {
                    int r = (dy <= 0) ? 2 : 1;
                    for (int dz = -r; dz <= r; ++dz) {
                        for (int dx = -r; dx <= r; ++dx) {
                            if (dy == 2 && (std::abs(dx) + std::abs(dz) > 1)) continue;
                            if (std::abs(dx) == r && std::abs(dz) == r) {
                                uint32_t bit = hash3i(tx + dx, topY + dy, tz + dz, seed_ ^ 0x1EAFu);
                                if ((bit & 1u) == 0u) continue;
                            }
                            if (dy == 1 && std::abs(dx) == 1 && std::abs(dz) == 1) continue;
                            putInChunk(tx + dx, topY + dy, tz + dz, BLOCK_LEAVES, true);
                        }
                    }
                }
            }
        }
    }

    // 6. Végétation de surface (buissons, herbes hautes)
    for (int lz = 0; lz < CHUNK_W; ++lz) for (int lx = 0; lx < CHUNK_W; ++lx) {
        int h = heights[lz][lx];
        if (h + 2 >= WORLD_H) continue;
        int wx = bx + lx, wz = bz + lz;
        if (cols[lz][lx].biome != Biome::Plaines && cols[lz][lx].biome != Biome::Foret) continue;
        if (c.blocks[c.idx(lx, h, lz)] != BLOCK_GRASS) continue;
        int i = c.idx(lx, h + 1, lz);
        if (c.blocks[i] != BLOCK_AIR) continue;
        uint32_t r = hash3i(wx, 7, wz, seed_ ^ 0xB05501u) % 1000u;
        if (r < 13u) c.blocks[i] = BLOCK_BUSH;
        else if (r < 92u) c.blocks[i] = BLOCK_TALLGRASS;
    }

    // 7. Grottes : champignons lumineux et amas de cristaux
    for (int y = 3; y < 58; ++y) {
        for (int lz = 0; lz < CHUNK_W; ++lz) for (int lx = 0; lx < CHUNK_W; ++lx) {
            int i = c.idx(lx, y, lz);
            if (c.blocks[i] != BLOCK_AIR) continue;
            if (y + 1 >= WORLD_H) continue;
            uint8_t below = c.blocks[c.idx(lx, y - 1, lz)];
            if (below != BLOCK_STONE && below != BLOCK_DEEPSTONE) continue;
            int wx = bx + lx, wz = bz + lz;
            uint32_t hv = hash3i(wx, y, wz, seed_ ^ 0xCAFE02u) & 0xFFFFu;
            if (hv < 150u) c.blocks[i] = BLOCK_MOONSHROOM;
            else if (y < 36 && hv >= 300u && hv < 335u) c.blocks[i] = BLOCK_AETHER_ORE;
        }
    }
}

} // namespace aetheria

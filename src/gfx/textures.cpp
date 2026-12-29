#include "textures.hpp"
#include "../core/blocks.hpp"
#include "../core/items.hpp"
#include "../core/math.hpp"
#include <cmath>
#include <cstring>
#include <algorithm>

namespace aetheria {
namespace {

struct RGBA { int r, g, b, a = 255; };

struct Canvas {
    TextureData& t;
    explicit Canvas(TextureData& t_) : t(t_) {}
    void px(int x, int y, RGBA c) {
        if (x < 0 || y < 0 || x >= t.w || y >= t.h) return;
        uint8_t* p = &t.rgba[(size_t(y) * t.w + x) * 4];
        float a = c.a / 255.0f;
        p[0] = uint8_t(clampf(float(c.r) * a + p[0] * (1 - a), 0, 255));
        p[1] = uint8_t(clampf(float(c.g) * a + p[1] * (1 - a), 0, 255));
        p[2] = uint8_t(clampf(float(c.b) * a + p[2] * (1 - a), 0, 255));
        p[3] = uint8_t(std::min(255, int(p[3] + c.a * (1.0f - p[3] / 255.0f))));
    }
    void rect(int x0, int y0, int x1, int y1, RGBA c) {
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) px(x, y, c);
    }
    void disc(float cx, float cy, float rad, RGBA c) {
        int x0 = int(std::floor(cx - rad)), x1 = int(std::ceil(cx + rad));
        int y0 = int(std::floor(cy - rad)), y1 = int(std::ceil(cy + rad));
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            if (dx * dx + dy * dy <= rad * rad) px(x, y, c);
        }
    }
    void eraseDisc(float cx, float cy, float rad) {
        int x0 = int(std::floor(cx - rad)), x1 = int(std::ceil(cx + rad));
        int y0 = int(std::floor(cy - rad)), y1 = int(std::ceil(cy + rad));
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
            float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            if (dx * dx + dy * dy <= rad * rad && x >= 0 && y >= 0 && x < t.w && y < t.h) {
                uint8_t* p = &t.rgba[(size_t(y) * t.w + x) * 4];
                p[0] = p[1] = p[2] = p[3] = 0;
            }
        }
    }
    void ellipse(float cx, float cy, float rx, float ry, RGBA c) {
        int x0 = int(std::floor(cx - rx)), x1 = int(std::ceil(cx + rx));
        int y0 = int(std::floor(cy - ry)), y1 = int(std::ceil(cy + ry));
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
            float dx = (x + 0.5f - cx) / rx, dy = (y + 0.5f - cy) / ry;
            if (dx * dx + dy * dy <= 1.0f) px(x, y, c);
        }
    }
    void line(float x0, float y0, float x1, float y1, float width, RGBA c) {
        int minx = int(std::floor(std::min(x0, x1) - width - 1)), maxx = int(std::ceil(std::max(x0, x1) + width + 1));
        int miny = int(std::floor(std::min(y0, y1) - width - 1)), maxy = int(std::ceil(std::max(y0, y1) + width + 1));
        float dx = x1 - x0, dy = y1 - y0, len2 = dx * dx + dy * dy;
        for (int y = miny; y <= maxy; ++y) for (int x = minx; x <= maxx; ++x) {
            float px_ = x + 0.5f, py_ = y + 0.5f;
            float tt = len2 > 0 ? clampf(((px_ - x0) * dx + (py_ - y0) * dy) / len2, 0, 1) : 0;
            float qx = x0 + dx * tt, qy = y0 + dy * tt;
            float d2 = (px_ - qx) * (px_ - qx) + (py_ - qy) * (py_ - qy);
            if (d2 <= width * width) px(x, y, c);
        }
    }
};

inline float rnd(int x, int y, uint32_t salt = 0) {
    return hashFloat(hash32(uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + salt * 2246822519u));
}
inline int irnd(int x, int y, uint32_t salt, int lo, int hi) {
    return lo + int(rnd(x, y, salt) * float(hi - lo + 1)) % (hi - lo + 1);
}
inline RGBA vary(RGBA c, float f) {
    return {int(clampf(c.r * f, 0, 255)), int(clampf(c.g * f, 0, 255)), int(clampf(c.b * f, 0, 255)), c.a};
}

void paintTile(Canvas& c, int ox, int oy, int tile) {
    const RGBA CLEAR{0, 0, 0, 0};
    auto P = [&](int x, int y, RGBA col) { c.px(ox + x, oy + y, col); };
    switch (tile) {
    case TILE_GRASS_TOP: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float n = rnd(x, y, 1) * 0.22f + rnd(x / 2, y / 2, 2) * 0.18f - 0.18f;
            // Base neutre et claire : la teinte de biome (biomeColorsFor) donne la couleur finale.
            RGBA col = vary({214, 220, 204}, 1.0f + n);
            uint32_t h = hash32(x * 131 + y * 977 + 5) % 41;
            if (h == 0) col = vary(col, 1.22f);
            if (h == 1) col = vary(col, 0.80f);
            if (h == 2) col = {244, 248, 232};
            P(x, y, col);
        }
    } break;
    case TILE_GRASS_SIDE: {
        for (int x = 0; x < 32; ++x) {
            int edge = 6 + irnd(x, 3, 9, 0, 4);
            for (int y = 0; y < 32; ++y) {
                if (y < edge) {
                    float n = rnd(x, y, 1) * 0.3f - 0.12f;
                    RGBA col = vary({214, 220, 204}, 1.0f + n);
                    if (y == edge - 1) col = vary(col, 0.72f);
                    P(x, y, col);
                } else {
                    float n = rnd(x, y, 3) * 0.28f - 0.12f;
                    RGBA col = vary({96, 66, 46}, 1.0f + n);
                    if (irnd(x / 3, y / 3, 4, 0, 9) == 0) col = vary(col, 0.72f);
                    P(x, y, col);
                }
            }
        }
    } break;
    case TILE_DIRT: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float n = rnd(x, y, 3) * 0.30f - 0.14f;
            RGBA col = vary({98, 68, 48}, 1.0f + n);
            if (irnd(x / 3, y / 3, 4, 0, 10) == 0) col = vary(col, 0.70f);
            if (irnd(x / 2, y / 2, 5, 0, 24) == 0) col = {142, 102, 72};
            P(x, y, col);
        }
    } break;
    case TILE_STONE: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float n = rnd(x / 2, y / 2, 11) * 0.22f + rnd(x, y, 12) * 0.10f - 0.14f;
            RGBA col = vary({118, 126, 140}, 1.0f + n);
            int crack = int(std::sin(x * 0.45f + y * 0.22f + rnd(x / 8, y / 8, 13) * 4.0f) * 2.0f);
            if (y == 9 + (x / 4) % 3 + crack && x > 3 && x < 27) col = vary(col, 0.68f);
            if (y == 23 - (x / 5) % 3 && x > 2 && x < 25) col = vary(col, 0.72f);
            if (irnd(x, y, 14, 0, 60) == 0) col = vary(col, 1.18f);
            P(x, y, col);
        }
    } break;
    case TILE_DEEPSTONE: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float n = rnd(x, y, 21) * 0.32f - 0.16f;
            RGBA col = vary({56, 60, 84}, 1.0f + n);
            if (hash32(x * 71 + y * 131 + 9) % 53 == 0) col = {110, 92, 170};
            if (hash32(x * 17 + y * 57 + 3) % 31 == 0) col = {38, 40, 58};
            if ((x + y * 3) % 29 == 0 && irnd(x / 4, y / 4, 22, 0, 2) == 0) col = {78, 84, 112};
            P(x, y, col);
        }
    } break;
    case TILE_SAND: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float n = rnd(x, y, 31) * 0.16f - 0.08f;
            RGBA col = vary({200, 160, 110}, 1.0f + n);
            if (irnd(x, y, 32, 0, 34) == 0) col = {162, 116, 76};
            if (irnd(x, y, 33, 0, 41) == 0) col = {228, 196, 144};
            if (std::sin((y + x * 0.4f) * 0.5f + rnd(x / 8, y / 8, 34) * 3.0f) > 0.86f) col = vary(col, 0.88f);
            P(x, y, col);
        }
    } break;
    case TILE_SANDSTONE_TOP: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float w = std::sin(x * 0.26f + std::sin(y * 0.2f) * 1.8f) + std::sin(y * 0.33f + x * 0.12f);
            float t = w * 0.25f + 0.5f;
            RGBA col{int(lerpf(158, 216, t)), int(lerpf(108, 168, t)), int(lerpf(70, 114, t))};
            col = vary(col, 0.94f + rnd(x, y, 41) * 0.12f);
            P(x, y, col);
        }
    } break;
    case TILE_SANDSTONE_SIDE: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            int band = y / 5;
            float shade = 0.86f + 0.2f * float((band * 37) % 5) / 4.0f;
            RGBA col = vary({188, 142, 94}, shade);
            if (y % 5 == 4) col = vary(col, 0.7f);
            if (rnd(x, y, 42) > 0.86f) col = vary(col, 1.12f);
            if (std::sin(x * 0.32f + band * 1.7f) > 0.9f) col = vary(col, 0.86f);
            P(x, y, col);
        }
    } break;
    case TILE_GRAVEL: {
        const RGBA pal[5] = {{112, 108, 106}, {90, 88, 92}, {140, 130, 120}, {76, 72, 70}, {126, 110, 96}};
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            int cell = int(rnd(x / 4, y / 4, 51) * 999) % 5;
            float n = rnd(x, y, 52) * 0.2f - 0.1f;
            RGBA col = vary(pal[cell], 1.0f + n);
            int lx = x % 4, ly = y % 4;
            if (lx == 0 || ly == 0) col = vary(col, 0.8f);
            if (lx == 2 && ly == 1) col = vary(col, 1.16f);
            P(x, y, col);
        }
    } break;
    case TILE_WATER: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float w = std::sin((x + y * 0.5f) * 0.42f) * 0.5f + std::sin(x * 0.15f - y * 0.5f) * 0.5f;
            // Eau neutre, profonde et peu bruitée, teintée par biome (turquoise, sombre, glacée...).
            RGBA col = vary({96, 140, 186}, 1.0f + w * 0.07f + rnd(x, y, 61) * 0.05f);
            if (w > 0.86f) col = {150, 192, 226, 200};
            col.a = 188;
            P(x, y, col);
        }
    } break;
    case TILE_WOOD_SIDE: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float ridge = std::sin(x * 0.85f + std::sin(y * 0.22f + x * 0.3f) * 1.3f);
            RGBA col = vary({118, 80, 48}, 1.0f + ridge * 0.12f + rnd(x, y, 71) * 0.12f - 0.05f);
            if (ridge < -0.84f) col = vary(col, 0.68f);
            if (irnd(x, y, 72, 0, 70) == 0) col = {184, 134, 76}; // goutte de sève
            P(x, y, col);
        }
    } break;
    case TILE_WOOD_TOP: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float dx = x - 15.5f, dy = y - 15.5f;
            float r = std::sqrt(dx * dx + dy * dy) + std::sin(std::atan2(dy, dx) * 5.0f) * 1.3f;
            int ring = int(r * 0.75f);
            RGBA col = vary({170, 124, 76}, 0.86f + 0.14f * float(ring % 2) + rnd(x, y, 73) * 0.08f);
            if (ring % 3 == 0) col = vary(col, 0.84f);
            if (x < 3 || y < 3 || x > 28 || y > 28) col = vary({104, 70, 42}, 0.9f + rnd(x, y, 74) * 0.2f);
            if (r < 2.2f) col = {120, 84, 50};
            P(x, y, col);
        }
    } break;
    case TILE_LEAVES: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float blob = rnd(x / 4, y / 4, 81) * 0.65f + rnd(x / 2, y / 2, 82) * 0.35f;
            // Feuillage plein (sans transparence) et peu bruité : lisible et sans effet « poivre » à distance.
            // Base neutre et claire : la teinte de biome (couleur par sommet) donne l'essence de l'arbre.
            RGBA col = vary({228, 234, 216}, 0.94f + 0.09f * blob + rnd(x, y, 84) * 0.06f);
            if (blob < 0.24f) col = vary(col, 0.84f);
            else if (blob > 0.78f) col = vary(col, 1.10f);
            if (irnd(x, y, 85, 0, 23) == 0) col = vary(col, 1.16f);
            if (irnd(x, y, 86, 0, 31) == 0) col = vary(col, 0.80f);
            P(x, y, col);
        }
    } break;
    case TILE_PLANKS: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            int board = y / 8, ly = y % 8;
            RGBA col = vary({186, 138, 82}, 0.92f + float((board * 53) % 4) * 0.035f + rnd(x / 3, y, 91) * 0.12f - 0.04f);
            if (ly == 7) col = vary({116, 82, 48}, 0.95f);
            if (ly == 0) col = vary(col, 1.08f);
            int seam = (board * 13 + 9) % 32;
            if (x == seam && ly < 7) col = vary({116, 82, 48}, 0.9f);
            if (ly == 3 && rnd(x / 4, board, 92) > 0.86f) col = vary(col, 0.82f);
            if (ly == 2 && rnd(x / 2, board, 93) > 0.94f) col = {128, 190, 122}; // nervure de sève
            P(x, y, col);
        }
    } break;
    case TILE_CRAFT_TOP: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            RGBA col = vary({138, 98, 60}, 0.94f + rnd(x / 2, y / 2, 101) * 0.12f);
            if (x == 0 || y == 0 || x == 31 || y == 31) col = {82, 56, 36};
            if (x == 10 || x == 21 || y == 10 || y == 21) col = vary(col, 0.6f);
            if (x == 9 || x == 20 || y == 9 || y == 20) col = vary(col, 1.14f);
            P(x, y, col);
        }
        c.rect(ox + 12, oy + 12, ox + 19, oy + 19, {34, 52, 66});
        c.rect(ox + 14, oy + 14, ox + 17, oy + 17, {90, 224, 228});
        c.rect(ox + 15, oy + 15, ox + 16, oy + 16, {220, 255, 250});
        c.px(ox + 16, oy + 8, {120, 235, 225}); c.px(ox + 16, oy + 23, {120, 235, 225});
        c.px(ox + 8, oy + 16, {120, 235, 225}); c.px(ox + 23, oy + 16, {120, 235, 225});
    } break;
    case TILE_CRAFT_SIDE: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            RGBA col = vary({166, 122, 72}, 0.92f + rnd(x / 3, y, 102) * 0.14f);
            if (y < 4) col = vary({110, 78, 46}, 0.95f + rnd(x, y, 103) * 0.12f);
            if (y % 8 == 7) col = {110, 78, 46};
            if (x == 0 || x == 31) col = {92, 64, 40};
            P(x, y, col);
        }
        // Scie et marteau stylisés
        c.line(ox + 6, oy + 24, ox + 13, oy + 11, 1.4f, {92, 96, 108});
        c.line(ox + 6, oy + 24, ox + 10, oy + 18, 1.0f, {208, 214, 224});
        c.line(ox + 19, oy + 25, ox + 25, oy + 12, 1.5f, {120, 84, 50});
        c.rect(ox + 21, oy + 9, ox + 28, oy + 12, {150, 156, 168});
        c.rect(ox + 22, oy + 9, ox + 27, oy + 10, {196, 204, 214});
    } break;
    case TILE_SNOW: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            RGBA col = vary({232, 242, 250}, 0.95f + rnd(x, y, 111) * 0.07f);
            if (rnd(x / 3, y / 3, 112) > 0.82f) col = {198, 222, 242};
            if (irnd(x, y, 113, 0, 60) == 0) col = {255, 255, 255};
            P(x, y, col);
        }
    } break;
    case TILE_STONE_BRICK: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            int row = y / 8, ly = y % 8;
            int off = (row % 2) * 8;
            int bx = (x + off) % 16, lx = (x + off) % 32;
            (void)lx;
            RGBA col = vary({132, 138, 152}, 0.92f + rnd(bx / 3 + row * 7, ly / 2, 121) * 0.16f + float(row % 2) * 0.05f);
            if (ly == 7 || bx == 15) col = {74, 78, 90};
            if (ly == 0 || bx == 0) col = vary(col, 1.14f);
            if (ly == 6 && rnd(x, row, 122) > 0.6f) col = vary(col, 0.8f);
            P(x, y, col);
        }
    } break;
    case TILE_BASALT: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            int colIdx = x / 5;
            float tone = 0.82f + float((colIdx * 29) % 5) * 0.055f;
            RGBA col = vary({72, 66, 72}, tone + rnd(x / 2, y / 3, 131) * 0.12f);
            if (x % 5 == 0) col = vary(col, 0.6f);
            if (x % 5 == 1) col = vary(col, 1.15f);
            if (y % 9 == 4 && rnd(x / 4, y / 9, 132) > 0.45f) col = vary(col, 0.78f);
            P(x, y, col);
        }
    } break;
    case TILE_EMBER: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float v = std::fabs(std::sin(x * 0.36f + std::sin(y * 0.30f) * 2.0f) + std::sin(y * 0.42f + x * 0.11f));
            RGBA col = vary({70, 34, 34}, 0.9f + rnd(x, y, 141) * 0.2f);
            if (v < 0.16f) col = {255, 196, 72};
            else if (v < 0.30f) col = {240, 116, 44};
            else if (v < 0.46f) col = {178, 64, 38};
            if (v < 0.10f) col = {255, 236, 150};
            P(x, y, col);
        }
    } break;
    case TILE_COAL_ORE: case TILE_IRON_ORE: case TILE_AETHER_ORE: {
        // Roche de base
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float n = rnd(x / 2, y / 2, 11) * 0.22f + rnd(x, y, 12) * 0.10f - 0.14f;
            RGBA col = vary({118, 126, 140}, 1.0f + n);
            P(x, y, col);
        }
        RGBA core, edge, hi;
        uint32_t salt;
        if (tile == TILE_COAL_ORE) { core = {26, 26, 32}; edge = {52, 52, 62}; hi = {96, 100, 116}; salt = 151; }
        else if (tile == TILE_IRON_ORE) { core = {196, 128, 84}; edge = {150, 92, 64}; hi = {240, 196, 144}; salt = 152; }
        else { core = {72, 214, 224}; edge = {40, 130, 168}; hi = {224, 255, 250}; salt = 153; }
        for (int k = 0; k < 6; ++k) {
            float cx = 5.0f + rnd(k, 1, salt) * 22.0f, cy = 5.0f + rnd(k, 2, salt) * 22.0f;
            float rad = 2.0f + rnd(k, 3, salt) * 2.4f;
            c.disc(ox + cx, oy + cy, rad + 1.1f, edge);
            c.disc(ox + cx, oy + cy, rad, core);
            c.disc(ox + cx - rad * 0.3f, oy + cy - rad * 0.3f, rad * 0.38f, hi);
        }
    } break;
    case TILE_AETHER_BLOCK: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float d1 = std::sin((x + y) * 0.33f), d2 = std::sin((x - y) * 0.27f + 1.0f);
            float t = 0.5f + 0.25f * d1 + 0.25f * d2;
            RGBA col{int(lerpf(34, 118, t)), int(lerpf(140, 232, t)), int(lerpf(168, 236, t))};
            col = vary(col, 0.92f + rnd(x, y, 161) * 0.14f);
            if (x == 0 || y == 0 || x == 31 || y == 31) col = {24, 96, 126};
            if ((x + y) % 16 == 3 && rnd(x, y, 162) > 0.55f) col = {214, 252, 255};
            if ((x - y + 64) % 19 == 5 && rnd(x, y, 163) > 0.7f) col = {184, 244, 252};
            P(x, y, col);
        }
    } break;
    case TILE_LAMP: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float r = std::sqrt((x - 15.5f) * (x - 15.5f) + (y - 15.5f) * (y - 15.5f)) / 21.0f;
            RGBA col{int(lerpf(255, 244, r)), int(lerpf(226, 172, r)), int(lerpf(140, 84, r))};
            col = vary(col, 0.95f + rnd(x, y, 171) * 0.1f);
            if (x < 3 || y < 3 || x > 28 || y > 28) col = vary({80, 60, 46}, 0.9f + rnd(x, y, 172) * 0.2f);
            if ((x == 3 || y == 3 || x == 28 || y == 28)) col = {58, 42, 32};
            if ((x + y) % 9 == 0 && x > 6 && x < 25 && y > 6 && y < 25) col = {255, 250, 214};
            P(x, y, col);
        }
    } break;
    case TILE_TORCH: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) P(x, y, CLEAR);
        c.rect(ox + 14, oy + 15, ox + 17, oy + 30, {124, 84, 48});
        c.rect(ox + 15, oy + 15, ox + 15, oy + 30, {158, 110, 64});
        c.ellipse(ox + 16.0f, oy + 11.0f, 5.2f, 6.6f, {255, 168, 52, 255});
        c.ellipse(ox + 16.0f, oy + 12.0f, 3.4f, 4.6f, {255, 220, 110, 255});
        c.ellipse(ox + 15.6f, oy + 13.0f, 1.8f, 2.4f, {255, 250, 214, 255});
        c.px(ox + 16, oy + 3, {255, 200, 90});
        c.px(ox + 12, oy + 6, {255, 190, 80});
    } break;
    case TILE_BUSH: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) P(x, y, CLEAR);
        c.ellipse(ox + 16, oy + 19, 10.5f, 8.5f, {34, 104, 70});
        c.ellipse(ox + 13, oy + 17, 7.0f, 6.0f, {48, 134, 86});
        c.ellipse(ox + 20, oy + 21, 6.0f, 5.0f, {40, 118, 78});
        c.ellipse(ox + 21, oy + 15, 4.4f, 4.0f, {64, 154, 96});
        c.line(ox + 16, oy + 26, ox + 16, oy + 30, 1.2f, {88, 62, 40});
        const float berries[5][2] = {{10, 20}, {17, 15}, {22, 21}, {14, 25}, {24, 16}};
        for (auto& b : berries) {
            c.disc(ox + b[0], oy + b[1], 1.9f, {196, 44, 52});
            c.disc(ox + b[0] - 0.6f, oy + b[1] - 0.6f, 0.8f, {255, 156, 132});
        }
    } break;
    case TILE_TALLGRASS: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) P(x, y, CLEAR);
        const float blades[7][3] = {{6, 30, 5}, {9, 30, 12}, {12, 30, 8}, {16, 30, 16}, {19, 31, 22}, {22, 30, 25}, {26, 30, 20}};
        for (auto& b : blades) {
            float bx = b[0], by = b[1], top = b[2];
            RGBA col = vary({198, 214, 186}, 0.85f + (bx * 0.013f));
            c.line(ox + bx, oy + by, ox + bx + (16 - bx) * 0.28f, oy + top, 1.25f, col);
            c.line(ox + bx, oy + by, ox + bx + (16 - bx) * 0.28f, oy + top + 6, 0.55f, {238, 246, 226});
        }
    } break;
    case TILE_MOONSHROOM: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) P(x, y, CLEAR);
        c.rect(ox + 14, oy + 19, ox + 17, oy + 30, {186, 204, 224});
        c.rect(ox + 15, oy + 19, ox + 15, oy + 30, {224, 236, 248});
        c.ellipse(ox + 16, oy + 16, 11.0f, 8.0f, {64, 128, 178});
        c.ellipse(ox + 16, oy + 14.5f, 9.6f, 6.4f, {108, 192, 228});
        c.ellipse(ox + 13, oy + 12.5f, 5.0f, 3.0f, {172, 238, 250});
        c.disc(ox + 10, oy + 16, 1.4f, {224, 252, 255});
        c.disc(ox + 20, oy + 14, 1.6f, {224, 252, 255});
        c.disc(ox + 16, oy + 18, 1.2f, {224, 252, 255});
    } break;
    case TILE_CACTUS_TOP: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float dx = x - 15.5f, dy = y - 15.5f;
            float a = std::atan2(dy, dx);
            float r = std::sqrt(dx * dx + dy * dy);
            RGBA col = vary({54, 134, 84}, 0.9f + 0.14f * std::sin(a * 8.0f) + rnd(x, y, 181) * 0.1f);
            if (r > 13.5f) col = {34, 92, 62};
            if (r < 3.0f) col = {124, 182, 112};
            if (r > 6.0f && r < 7.2f) col = vary(col, 0.8f);
            if ((int(std::sin(a * 8.0f) * 100) % 3 == 0) && r > 9.0f && r < 13.0f) col = {214, 222, 168};
            P(x, y, col);
        }
    } break;
    case TILE_CACTUS_SIDE: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float ridge = std::sin(x * 0.82f);
            RGBA col = vary({50, 126, 80}, 1.0f + ridge * 0.14f + rnd(x, y, 182) * 0.1f - 0.05f);
            if (x < 2 || x > 29) col = vary(col, 0.7f);
            if (ridge < -0.8f) col = vary(col, 0.78f);
            if ((x % 6 == 2) && (y % 8 == 3 + (x / 6) % 3)) col = {214, 224, 176};
            P(x, y, col);
        }
    } break;
    case TILE_BEDROCK: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float v = rnd(x / 3, y / 3, 191) * 0.6f + rnd(x, y, 192) * 0.4f;
            RGBA col = vary({44, 44, 54}, 0.55f + v * 0.9f);
            if (v > 0.8f) col = {86, 86, 98};
            if (v < 0.2f) col = {22, 22, 28};
            P(x, y, col);
        }
    } break;
    // --- v0.6.0 « Renaissance » : nouveaux sols, bois et flore
    case TILE_PODZOL_TOP: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float n = rnd(x, y, 601) * 0.25f + rnd(x / 3, y / 3, 602) * 0.2f;
            RGBA col = vary({92, 72, 46}, 0.82f + n);
            if (irnd(x, y, 603, 0, 13) == 0) col = {150, 112, 62};
            if (irnd(x, y, 604, 0, 17) == 0) col = {64, 86, 52};
            if (std::sin(x * 0.8f + y * 0.3f + rnd(x / 4, y / 4, 605) * 4.0f) > 0.82f) col = vary(col, 0.78f);
            P(x, y, col);
        }
    } break;
    case TILE_PODZOL_SIDE: {
        for (int x = 0; x < 32; ++x) {
            int edge = 6 + irnd(x, 7, 606, 0, 4);
            for (int y = 0; y < 32; ++y) {
                RGBA col;
                if (y < edge) {
                    col = vary({92, 72, 46}, 0.86f + rnd(x, y, 601) * 0.24f);
                    if (irnd(x, y, 603, 0, 9) == 0) col = {140, 102, 58};
                } else {
                    col = vary({96, 68, 48}, 0.84f + rnd(x, y, 3) * 0.28f);
                    if (irnd(x / 3, y / 3, 4, 0, 10) == 0) col = vary(col, 0.72f);
                }
                P(x, y, col);
            }
        }
    } break;
    case TILE_MOSS_TOP: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float n = rnd(x, y, 611) * 0.24f + rnd(x / 2, y / 2, 612) * 0.2f - 0.15f;
            RGBA col = vary({200, 212, 190}, 1.0f + n);
            if (irnd(x, y, 613, 0, 19) == 0) col = {242, 246, 226};
            if (irnd(x, y, 614, 0, 23) == 0) col = {158, 174, 156};
            P(x, y, col);
        }
    } break;
    case TILE_MOSS_SIDE: {
        for (int x = 0; x < 32; ++x) {
            int edge = 6 + irnd(x, 8, 615, 0, 5);
            for (int y = 0; y < 32; ++y) {
                RGBA col;
                if (y < edge) col = vary({200, 212, 190}, 0.86f + rnd(x, y, 611) * 0.25f);
                else col = vary({96, 68, 48}, 0.84f + rnd(x, y, 3) * 0.28f);
                P(x, y, col);
            }
        }
    } break;
    case TILE_MUD: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float n = rnd(x / 2, y / 2, 621) * 0.26f + rnd(x, y, 622) * 0.12f;
            RGBA col = vary({72, 58, 48}, 0.82f + n);
            if (std::sin(x * 0.35f + std::sin(y * 0.2f) * 2.2f) > 0.78f) col = vary(col, 0.72f);
            if (irnd(x, y, 623, 0, 31) == 0) col = {108, 122, 92};
            P(x, y, col);
        }
    } break;
    case TILE_ICE: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float n = rnd(x / 3, y / 3, 631) * 0.14f + rnd(x, y, 632) * 0.08f;
            RGBA col = vary({132, 190, 224}, 0.9f + n);
            float crack = std::sin(x * 0.42f + y * 0.21f + rnd(x / 5, y / 5, 633) * 3.0f);
            if (crack > 0.88f) col = {214, 242, 252};
            if (crack < -0.9f) col = {92, 150, 196};
            if (irnd(x / 2, y / 2, 634, 0, 29) == 0) col = {190, 230, 248};
            P(x, y, col);
        }
    } break;
    case TILE_MOSSY_STONE: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float moss = rnd(x / 4, y / 4, 641) * 0.7f + rnd(x, y, 642) * 0.3f;
            RGBA col = vary({116, 124, 136}, 0.86f + rnd(x, y, 643) * 0.25f);
            if (moss > 0.58f) col = vary({62, 126, 74}, 0.82f + rnd(x, y, 644) * 0.32f);
            if (moss > 0.78f) col = {100, 166, 96};
            if (irnd(x / 3, y / 3, 645, 0, 11) == 0) col = vary(col, 0.74f);
            P(x, y, col);
        }
    } break;
    case TILE_SPRUCE_LOG_SIDE: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float ridge = std::sin(x * 0.9f + std::sin(y * 0.18f + x * 0.2f) * 1.2f);
            RGBA col = vary({66, 48, 36}, 0.92f + ridge * 0.14f + rnd(x, y, 651) * 0.14f - 0.05f);
            if (ridge < -0.86f) col = vary(col, 0.64f);
            if (irnd(x, y, 652, 0, 41) == 0) col = {108, 82, 58};
            P(x, y, col);
        }
    } break;
    case TILE_SPRUCE_LOG_TOP: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float dx = x - 15.5f, dy = y - 15.5f;
            float r = std::sqrt(dx * dx + dy * dy);
            int ring = int(r * 0.78f + std::sin(std::atan2(dy, dx) * 6.0f) * 0.6f);
            RGBA col = vary({170, 132, 88}, 0.86f + 0.14f * float(ring % 2) + rnd(x, y, 653) * 0.08f);
            if (x < 3 || y < 3 || x > 28 || y > 28) col = vary({58, 42, 32}, 0.9f);
            if (r < 2.2f) col = {104, 76, 52};
            P(x, y, col);
        }
    } break;
    case TILE_CHERRY_LOG_SIDE: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float ridge = std::sin(y * 0.7f + std::sin(x * 0.25f) * 1.4f);
            RGBA col = vary({74, 42, 56}, 0.9f + ridge * 0.12f + rnd(x, y, 661) * 0.12f - 0.04f);
            if (std::fabs(std::sin(y * 0.42f + x * 0.1f)) > 0.93f) col = {132, 78, 96};
            if (x < 2 || x > 29) col = vary(col, 0.72f);
            P(x, y, col);
        }
    } break;
    case TILE_CHERRY_LOG_TOP: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float dx = x - 15.5f, dy = y - 15.5f;
            float r = std::sqrt(dx * dx + dy * dy) + std::sin(std::atan2(dy, dx) * 5.0f) * 1.1f;
            int ring = int(r * 0.8f);
            RGBA col = vary({186, 128, 142}, 0.86f + 0.14f * float(ring % 2) + rnd(x, y, 662) * 0.08f);
            if (x < 3 || y < 3 || x > 28 || y > 28) col = vary({68, 38, 52}, 0.95f);
            if (r < 2.2f) col = {128, 76, 94};
            P(x, y, col);
        }
    } break;
    case TILE_ACACIA_LOG_SIDE: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float ridge = std::sin(x * 0.6f + std::sin(y * 0.22f + x * 0.15f) * 1.6f);
            RGBA col = vary({116, 96, 72}, 0.9f + ridge * 0.13f + rnd(x, y, 671) * 0.14f - 0.04f);
            if (ridge < -0.82f) col = vary(col, 0.66f);
            if (std::sin(y * 0.5f + x * 0.22f) > 0.92f) col = {166, 142, 106};
            P(x, y, col);
        }
    } break;
    case TILE_ACACIA_LOG_TOP: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float dx = x - 15.5f, dy = y - 15.5f;
            float r = std::sqrt(dx * dx + dy * dy);
            int ring = int(r * 0.72f + std::sin(std::atan2(dy, dx) * 4.0f) * 0.9f);
            RGBA col = vary({176, 142, 96}, 0.86f + 0.14f * float(ring % 2) + rnd(x, y, 672) * 0.08f);
            if (x < 3 || y < 3 || x > 28 || y > 28) col = vary({102, 84, 64}, 0.92f);
            if (r < 2.2f) col = {126, 98, 66};
            P(x, y, col);
        }
    } break;
    case TILE_MANGROVE_LOG_SIDE: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float ridge = std::sin(x * 0.75f + std::sin(y * 0.3f) * 1.5f);
            RGBA col = vary({64, 56, 44}, 0.88f + ridge * 0.14f + rnd(x, y, 681) * 0.15f - 0.04f);
            if (ridge < -0.84f) col = vary(col, 0.62f);
            if (irnd(x, y, 682, 0, 23) == 0) col = {82, 112, 66};
            if (x < 2 || x > 29) col = vary(col, 0.75f);
            P(x, y, col);
        }
    } break;
    case TILE_MANGROVE_LOG_TOP: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float dx = x - 15.5f, dy = y - 15.5f;
            float r = std::sqrt(dx * dx + dy * dy) + std::sin(std::atan2(dy, dx) * 7.0f) * 1.0f;
            int ring = int(r * 0.8f);
            RGBA col = vary({136, 116, 84}, 0.86f + 0.14f * float(ring % 2) + rnd(x, y, 683) * 0.08f);
            if (x < 3 || y < 3 || x > 28 || y > 28) col = vary({58, 50, 40}, 0.94f);
            if (r < 2.2f) col = {94, 78, 58};
            P(x, y, col);
        }
    } break;
    case TILE_MUSH_STEM: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float fib = std::sin(x * 0.9f + std::sin(y * 0.25f) * 1.2f);
            RGBA col = vary({206, 196, 172}, 0.9f + fib * 0.08f + rnd(x, y, 691) * 0.1f - 0.04f);
            if (x < 2 || x > 29) col = vary(col, 0.78f);
            if (irnd(x, y, 692, 0, 27) == 0) col = {164, 148, 132};
            P(x, y, col);
        }
    } break;
    case TILE_MUSH_CAP: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float n = rnd(x / 3, y / 3, 693) * 0.22f + rnd(x, y, 694) * 0.1f;
            RGBA col = vary({78, 62, 138}, 0.86f + n);
            if (y > 24) col = vary({106, 86, 164}, 0.9f + n);
            if (std::sin(x * 0.45f + y * 0.3f) > 0.86f) col = vary(col, 0.8f);
            int sx = x % 11 - 5, sy = y % 9 - 4;
            if (sx * sx + sy * sy <= 5 && (x / 11 + y / 9) % 2 == 0) col = {176, 242, 248};
            P(x, y, col);
        }
    } break;
    case TILE_REED: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) P(x, y, CLEAR);
        const float reeds[6][2] = {{6, 3}, {10, 8}, {15, 2}, {19, 6}, {23, 10}, {26, 4}};
        for (auto& r : reeds) {
            c.line(ox + r[0], oy + 31, ox + r[0] + (16 - r[0]) * 0.12f, oy + r[1], 1.25f, {200, 212, 186});
            c.line(ox + r[0] + 0.6f, oy + 31, ox + r[0] + (16 - r[0]) * 0.12f + 0.6f, oy + r[1], 0.5f, {238, 242, 220});
            c.ellipse(ox + r[0] + (16 - r[0]) * 0.12f, oy + r[1] + 3, 1.9f, 4.4f, {154, 112, 68});
            c.px(ox + r[0] + (16 - r[0]) * 0.12f, oy + r[1] + 1, {206, 166, 112});
        }
    } break;
    case TILE_FERN: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) P(x, y, CLEAR);
        for (int k = 0; k < 5; ++k) {
            float a = -0.9f + k * 0.45f;
            float ex = 16 + std::sin(a) * 13, ey = 5 + std::fabs(std::cos(a)) * 5;
            c.line(ox + 16, oy + 30, ox + ex, oy + ey, 1.2f, vary({196, 212, 184}, 0.85f + k * 0.05f));
            for (int t = 1; t <= 4; ++t) {
                float f = float(t) / 5.0f;
                float px_ = 16 + (ex - 16) * f, py_ = 30 + (ey - 30) * f;
                float len = 4.2f * (1.0f - f * 0.55f);
                c.line(ox + px_, oy + py_, ox + px_ - len, oy + py_ - 2.5f, 0.8f, {230, 240, 214});
                c.line(ox + px_, oy + py_, ox + px_ + len, oy + py_ - 2.5f, 0.8f, {178, 196, 168});
            }
        }
    } break;
    case TILE_FLOWER_RED: case TILE_FLOWER_BLUE: case TILE_FLOWER_PINK: case TILE_FLOWER_GOLD: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) P(x, y, CLEAR);
        RGBA petal = tile == TILE_FLOWER_RED ? RGBA{226, 72, 68} : (tile == TILE_FLOWER_BLUE ? RGBA{96, 142, 238} :
                     (tile == TILE_FLOWER_PINK ? RGBA{242, 146, 198} : RGBA{248, 212, 86}));
        RGBA petalL = vary(petal, 1.25f), petalD = vary(petal, 0.72f);
        c.line(ox + 16, oy + 31, ox + 16, oy + 16, 1.3f, {66, 142, 84});
        c.line(ox + 16, oy + 25, ox + 11, oy + 21, 1.0f, {82, 158, 92});
        c.line(ox + 16, oy + 23, ox + 21, oy + 19, 1.0f, {82, 158, 92});
        for (int k = 0; k < 5; ++k) {
            float a = k * 1.2566f - 0.4f;
            float fx = 16 + std::cos(a) * 5.4f, fy = 12 + std::sin(a) * 5.4f;
            c.ellipse(ox + fx, oy + fy, 4.2f, 3.6f, petalD);
            c.ellipse(ox + fx - 0.4f, oy + fy - 0.4f, 3.2f, 2.7f, petal);
            c.disc(ox + fx - 1.1f, oy + fy - 1.1f, 1.2f, petalL);
        }
        c.disc(ox + 16, oy + 12, 3.0f, tile == TILE_FLOWER_GOLD ? RGBA{172, 110, 48} : RGBA{250, 230, 132});
        c.disc(ox + 15.4f, oy + 11.4f, 1.2f, {255, 250, 222});
    } break;
    case TILE_DRY_BUSH: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) P(x, y, CLEAR);
        const float br[6][4] = {{16, 30, 9, 14}, {16, 30, 23, 12}, {12, 22, 6, 10}, {20, 22, 26, 8}, {14, 18, 14, 4}, {18, 20, 21, 5}};
        for (auto& b : br) {
            c.line(ox + b[0], oy + b[1], ox + b[2], oy + b[3], 1.5f, vary({134, 102, 66}, 0.86f + rnd(int(b[2]), int(b[3]), 701) * 0.28f));
            c.line(ox + b[0], oy + b[1], ox + b[2], oy + b[3], 0.6f, {182, 146, 98});
        }
        c.line(ox + 8, oy + 13, ox + 4, oy + 8, 1.0f, {152, 116, 76});
        c.line(ox + 24, oy + 12, ox + 28, oy + 6, 1.0f, {152, 116, 76});
    } break;
    case TILE_LILY: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) P(x, y, CLEAR);
        c.disc(ox + 16, oy + 16, 12.0f, {40, 116, 76});
        c.disc(ox + 16, oy + 16, 11.0f, {56, 148, 86});
        c.line(ox + 16, oy + 16, ox + 28, oy + 16, 3.2f, CLEAR);
        c.line(ox + 16, oy + 16, ox + 16, oy + 4, 0.8f, {98, 186, 108});
        c.line(ox + 16, oy + 16, ox + 5, oy + 22, 0.8f, {98, 186, 108});
        c.line(ox + 16, oy + 16, ox + 25, oy + 26, 0.8f, {36, 104, 68});
        c.ellipse(ox + 12, oy + 11, 5.4f, 4.2f, {110, 196, 112});
        c.disc(ox + 16, oy + 16, 2.2f, {242, 214, 244});
        c.disc(ox + 15.4f, oy + 15.4f, 1.0f, {255, 246, 200});
    } break;
    case TILE_KELP: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) P(x, y, CLEAR);
        for (int k = 0; k < 3; ++k) {
            float bx = 9 + k * 7;
            for (int y = 30; y >= 2; y -= 2) {
                float sway = std::sin((30 - y) * 0.3f + k * 1.7f) * 2.6f;
                c.line(ox + bx + sway * 0.6f, oy + y, ox + bx + sway, oy + y - 3, 1.4f, vary({44, 128, 96}, 0.8f + k * 0.08f + (30 - y) * 0.006f));
            }
            for (int t = 0; t < 4; ++t) {
                float yy = 7 + t * 6 + k * 2;
                float sway = std::sin((30 - yy) * 0.3f + k * 1.7f) * 2.6f;
                c.ellipse(ox + bx + sway - 2.4f, oy + yy, 2.8f, 1.6f, {76, 170, 122});
                c.ellipse(ox + bx + sway + 2.4f, oy + yy + 1.5f, 2.8f, 1.6f, {58, 146, 108});
            }
        }
    } break;
    case TILE_VINE: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) P(x, y, CLEAR);
        for (int k = 0; k < 4; ++k) {
            float bx = 5 + k * 7.4f;
            for (int y = 0; y < 32; y += 2) {
                float sway = std::sin(y * 0.26f + k * 1.5f) * 1.8f;
                c.px(ox + int(bx + sway), oy + y, vary({190, 206, 180}, 0.85f + (k % 2) * 0.2f));
                c.px(ox + int(bx + sway), oy + y + 1, {152, 172, 152});
            }
            for (int t = 0; t < 5; ++t) {
                float yy = 4 + t * 6 + (k % 2) * 2;
                float sway = std::sin(yy * 0.26f + k * 1.5f) * 1.8f;
                c.ellipse(ox + bx + sway - 2.1f, oy + yy, 2.6f, 2.0f, {224, 236, 212});
                c.ellipse(ox + bx + sway + 2.1f, oy + yy + 2, 2.6f, 2.0f, {176, 196, 172});
                if (t == 2) c.disc(ox + bx + sway, oy + yy + 1, 1.4f, {238, 180, 220});
            }
        }
    } break;
    case TILE_MOSS_CARPET: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float n = rnd(x, y, 711) * 0.3f + rnd(x / 2, y / 2, 712) * 0.2f;
            RGBA col = vary({198, 210, 188}, 0.78f + n);
            if (irnd(x, y, 713, 0, 21) == 0) col = {240, 244, 224};
            if (irnd(x, y, 714, 0, 17) == 0) col = {158, 176, 156};
            P(x, y, col);
        }
    } break;
    case TILE_BEACON_SIDE: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            RGBA col = vary({30, 40, 58}, 0.9f + rnd(x, y, 201) * 0.2f);
            if (x < 2 || x > 29 || y < 2 || y > 29) col = vary({22, 28, 42}, 0.9f + rnd(x, y, 202) * 0.2f + (x == 2 || y == 2 ? 0.2f : 0.0f));
            bool rune = (x == 8 || x == 23) && (y % 6 >= 1 && y % 6 <= 4);
            bool rune2 = (y == 10 || y == 21) && ((x >= 8 && x <= 15) || (x >= 16 && x <= 23));
            if (rune || rune2) col = {88, 222, 232};
            P(x, y, col);
        }
        c.disc(ox + 16, oy + 16, 3.4f, {70, 190, 214});
        c.disc(ox + 16, oy + 16, 2.0f, {206, 252, 255});
    } break;
    case TILE_BEACON_TOP: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float dx = x - 15.5f, dy = y - 15.5f;
            float r = std::sqrt(dx * dx + dy * dy);
            RGBA col = vary({26, 34, 52}, 0.9f + rnd(x, y, 211) * 0.2f);
            int ring = int(r);
            if (r < 3.2f) col = {226, 255, 252};
            else if (ring % 4 == 0 && r < 15.0f) col = {76, 214, 228};
            else if (ring % 4 == 1 && r < 14.0f) col = {42, 128, 152};
            if (r > 14.5f) col = {20, 28, 44};
            if ((x == 16 || y == 16) && r > 4 && r < 13) col = {160, 246, 248};
            P(x, y, col);
        }
    } break;
    default: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            P(x, y, {int(80 + (tile * 53) % 120), int(80 + rnd(x, y, tile + 300) * 60), int(90 + rnd(x, y, tile + 400) * 60)});
        }
    } break;
    }
}

inline void sampleTile(const TextureData& atlas, int tile, float u, float v, int& r, int& g, int& b, int& a, float shade) {
    int tx = tile & 7, ty = (tile >> 3) & 7;
    int sx = std::clamp(int(u * 32.0f), 0, 31), sy = std::clamp(int(v * 32.0f), 0, 31);
    const uint8_t* p = &atlas.rgba[((size_t(ty * 32 + sy) * atlas.w) + (tx * 32 + sx)) * 4];
    r = int(clampf(p[0] * shade, 0, 255)); g = int(clampf(p[1] * shade, 0, 255)); b = int(clampf(p[2] * shade, 0, 255)); a = p[3];
}

void drawIsoCube(Canvas& c, const TextureData& terrain, int ox, int oy, uint8_t topTile, uint8_t sideTile) {
    // Cube isométrique : sommets (centre haut 16,3), (28,9), (16,15), (4,9) ; faces jusqu'à y=29.
    const float cx = 16.0f, topY = 3.0f, midY = 15.0f, bottomY = 29.0f, hw = 11.5f, hh = 6.0f;
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
        float fx = x + 0.5f - cx, fy = y + 0.5f;
        // Face du dessus : losange entre y=topY et y=midY
        if (fy >= topY && fy <= midY) {
            float ty = (fy - topY) / (midY - topY); // 0..1
            float halfW = hw * (ty < 0.5f ? ty * 2.0f : (1.0f - ty) * 2.0f);
            if (std::fabs(fx) <= halfW) {
                // Coordonnées losange : u = (fx/hw + (fy-topY)/(2hh)) / 2 ...
                float vv = (fy - topY) / (2.0f * hh); // 0..1
                float uu = fx / (2.0f * hw) + vv * 0.5f + 0.25f;
                // uu attendu dans [0,1] : vérifions : au sommet haut fx=0,vv=0 -> 0.25 ; sommet droit fx=hw,vv=0.5 -> 0.25+0.5+0.5?
                // Utilisons une base explicite : P = T + u*(R-T) + v*(L-T), T=(0,0), R=(hw,hh), L=(-hw,hh)
                float v2 = (fy - topY) / hh; // 0..2
                float dR = (fx / hw + v2) * 0.5f; // coefficient R
                float dL = (v2 - fx / hw) * 0.5f; // coefficient L
                if (dR >= 0 && dR <= 1 && dL >= 0 && dL <= 1) {
                    int r, g, b, a;
                    sampleTile(terrain, topTile, dR, dL, r, g, b, a, 1.0f);
                    if (a > 0) c.px(ox + x, oy + y, {r, g, b, 255});
                    continue;
                }
                (void)uu; (void)ty;
            }
        }
        // Faces latérales : y de midY à bottomY
        if (fy >= midY && fy <= bottomY) {
            float yy = (fy - midY) / (bottomY - midY); // 0..1
            // bord gauche: x = -hw + hw*yy ... en haut la face gauche va de x=-hw à 0, en bas de -hw à 0
            if (fx < 0 && fx >= -hw - 0.001f) {
                float uu = (fx + hw) / hw; // 0..1 gauche→droite
                int r, g, b, a;
                sampleTile(terrain, sideTile, uu, yy, r, g, b, a, 0.78f);
                if (a > 0) c.px(ox + x, oy + y, {r, g, b, 255});
            } else if (fx >= 0 && fx <= hw) {
                float uu = fx / hw;
                int r, g, b, a;
                sampleTile(terrain, sideTile, uu, yy, r, g, b, a, 0.58f);
                if (a > 0) c.px(ox + x, oy + y, {r, g, b, 255});
            }
        }
    }
}

void drawFlatTile(Canvas& c, const TextureData& terrain, int ox, int oy, int tile, float scale = 1.0f) {
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
        int r, g, b, a;
        sampleTile(terrain, tile, (x + 0.5f) / 32.0f * scale + (1.0f - scale) * 0.5f, (y + 0.5f) / 32.0f * scale + (1.0f - scale) * 0.5f, r, g, b, a, 1.0f);
        if (a > 0) c.px(ox + x, oy + y, {r, g, b, 255});
    }
}

void drawItemIcon(Canvas& c, const TextureData& terrain, int ox, int oy, int item, const BlockDef& bd) {
    RGBA CLEAR{0, 0, 0, 0};
    auto clear = [&]() { for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) c.px(ox + x, oy + y, CLEAR); };
    switch (item) {
    case ITEM_STICK: {
        clear();
        c.line(ox + 8, oy + 25, ox + 23, oy + 6, 2.4f, {104, 68, 40});
        c.line(ox + 8, oy + 25, ox + 23, oy + 6, 1.4f, {170, 120, 68});
        c.disc(ox + 23, oy + 6, 3.2f, {120, 196, 124});
        c.disc(ox + 22, oy + 5, 1.5f, {196, 240, 184});
    } break;
    case ITEM_COAL: {
        clear();
        c.ellipse(ox + 15, oy + 18, 10, 8, {32, 32, 40});
        c.ellipse(ox + 12, oy + 15, 5.4f, 4.4f, {62, 62, 76});
        c.ellipse(ox + 20, oy + 21, 5.0f, 4.0f, {48, 48, 60});
        c.ellipse(ox + 10, oy + 13, 2.0f, 1.4f, {120, 124, 142});
        c.ellipse(ox + 19, oy + 19, 1.6f, 1.2f, {100, 104, 122});
    } break;
    case ITEM_IRON: {
        clear();
        // Lingot trapézoïdal
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float fx = x + 0.5f, fy = y + 0.5f;
            if (fy >= 11 && fy <= 15 && fx >= 5 + (fy - 11) * 1.0f && fx <= 27 - (fy - 11) * 1.0f) c.px(ox + x, oy + y, {236, 224, 208});
            else if (fy > 15 && fy <= 23 && fx >= 10 && fx <= 26) c.px(ox + x, oy + y, {176, 166, 164});
            else if (fy > 15 && fy <= 23 && fx >= 4 && fx < 10 && fx >= 4 + (fy - 15) * 0.6f) c.px(ox + x, oy + y, {104, 98, 106});
            if (fy >= 10 && fy <= 23 && fx >= 4 && fx <= 27) {
                // contour
                bool edge = (fy == 10 || fy == 23) && fx >= 6 && fx <= 26;
                if (edge) c.px(ox + x, oy + y, {64, 60, 72});
            }
        }
        c.line(ox + 9, oy + 12.5f, ox + 23, oy + 12.5f, 0.8f, {255, 250, 240});
        c.line(ox + 12, oy + 18, ox + 24, oy + 18, 0.6f, {206, 198, 196});
    } break;
    case ITEM_AETHER_SHARD: {
        clear();
        // Cristal cyan taillé
        auto tri = [&](float x0, float y0, float x1, float y1, float x2, float y2, RGBA col) {
            float minx = std::min({x0, x1, x2}), maxx = std::max({x0, x1, x2});
            float miny = std::min({y0, y1, y2}), maxy = std::max({y0, y1, y2});
            auto sign = [](float ax, float ay, float bx, float by, float cx, float cy) { return (ax - cx) * (by - cy) - (bx - cx) * (ay - cy); };
            for (int y = int(miny); y <= int(maxy); ++y) for (int x = int(minx); x <= int(maxx); ++x) {
                float px_ = x + 0.5f, py_ = y + 0.5f;
                float d1 = sign(px_, py_, x0, y0, x1, y1), d2 = sign(px_, py_, x1, y1, x2, y2), d3 = sign(px_, py_, x2, y2, x0, y0);
                bool neg = (d1 < 0) || (d2 < 0) || (d3 < 0), pos = (d1 > 0) || (d2 > 0) || (d3 > 0);
                if (!(neg && pos)) c.px(ox + x, oy + y, col);
            }
        };
        tri(ox + 16, oy + 3, ox + 24, oy + 14, ox + 16, oy + 18, {130, 236, 242});
        tri(ox + 16, oy + 3, ox + 16, oy + 18, ox + 8, oy + 14, {70, 184, 208});
        tri(ox + 8, oy + 14, ox + 16, oy + 18, ox + 12, oy + 29, {44, 134, 170});
        tri(ox + 16, oy + 18, ox + 24, oy + 14, ox + 21, oy + 29, {32, 100, 140});
        tri(ox + 16, oy + 18, ox + 12, oy + 29, ox + 21, oy + 29, {60, 164, 194});
        c.line(ox + 16, oy + 5, ox + 16, oy + 17, 0.7f, {232, 255, 255});
        c.line(ox + 11, oy + 14, ox + 16, oy + 8, 0.6f, {210, 252, 255});
    } break;
    case ITEM_FIBER: {
        clear();
        for (int k = 0; k < 4; ++k) {
            float x0 = 6 + k * 5.0f;
            c.line(ox + x0, oy + 26, ox + x0 + 7 - k * 2.0f, oy + 5 + k * 2.0f, 1.6f, {58, 140, 86});
            c.line(ox + x0, oy + 26, ox + x0 + 7 - k * 2.0f, oy + 5 + k * 2.0f, 0.7f, {128, 200, 120});
            c.disc(ox + x0 + 7 - k * 2.0f, oy + 5 + k * 2.0f, 1.6f, {156, 214, 130});
        }
        c.ellipse(ox + 16, oy + 21, 6.5f, 3.0f, {182, 138, 76});
        c.line(ox + 11, oy + 20, ox + 21, oy + 22, 0.8f, {116, 82, 46});
    } break;
    case ITEM_LUMEN_DUST: {
        clear();
        c.ellipse(ox + 14, oy + 20, 8.0f, 5.0f, {240, 200, 84});
        c.ellipse(ox + 12, oy + 18, 4.0f, 2.6f, {255, 236, 150});
        c.ellipse(ox + 20, oy + 21, 4.0f, 2.4f, {214, 166, 62});
        const float st[4][2] = {{7, 9}, {23, 8}, {17, 13}, {10, 14}};
        for (auto& s : st) { c.disc(ox + s[0], oy + s[1], 1.4f, {255, 248, 190}); c.px(ox + s[0], oy + s[1], {255, 255, 240}); }
    } break;
    case ITEM_SHADOW_SHARD: {
        clear();
        c.line(ox + 9, oy + 24, ox + 20, oy + 6, 4.4f, {48, 36, 82});
        c.line(ox + 9, oy + 24, ox + 20, oy + 6, 2.4f, {96, 74, 164});
        c.line(ox + 11, oy + 22, ox + 21, oy + 9, 1.0f, {164, 138, 230});
        c.line(ox + 15, oy + 21, ox + 24, oy + 20, 2.0f, {44, 32, 74});
        c.disc(ox + 20, oy + 6, 1.6f, {226, 208, 255});
    } break;
    case ITEM_BERRY: {
        clear();
        const float pos[5][2] = {{12, 17}, {20, 15}, {16, 22}, {22, 23}, {10, 24}};
        for (auto& p : pos) {
            c.disc(ox + p[0], oy + p[1], 4.6f, {164, 32, 48});
            c.disc(ox + p[0], oy + p[1], 3.8f, {206, 48, 58});
            c.disc(ox + p[0] - 1.4f, oy + p[1] - 1.4f, 1.3f, {255, 154, 136});
        }
        c.line(ox + 16, oy + 12, ox + 17, oy + 5, 1.0f, {66, 120, 72});
        c.ellipse(ox + 20, oy + 8, 4.0f, 2.0f, {86, 158, 96});
    } break;
    case ITEM_MEAT: {
        clear();
        c.ellipse(ox + 18, oy + 14, 9.0f, 7.4f, {152, 72, 48});
        c.ellipse(ox + 17, oy + 13, 7.2f, 5.8f, {188, 102, 66});
        c.ellipse(ox + 15, oy + 11, 3.4f, 2.0f, {232, 164, 112});
        c.line(ox + 12, oy + 19, ox + 5, oy + 26, 3.0f, {236, 228, 212});
        c.disc(ox + 5, oy + 26, 2.6f, {246, 240, 224});
        c.disc(ox + 4, oy + 28, 2.2f, {246, 240, 224});
    } break;
    case ITEM_MUSHROOM: {
        clear();
        // Champignon-Lune : pied pâle et chapeau violet constellé de points lumineux
        c.ellipse(ox + 16, oy + 23, 4.6f, 6.2f, {188, 180, 212});
        c.ellipse(ox + 14.4f, oy + 23, 2.0f, 5.2f, {228, 224, 242});
        c.ellipse(ox + 20, oy + 25, 1.4f, 3.0f, {140, 132, 176});
        c.ellipse(ox + 16, oy + 13, 13.0f, 8.2f, {64, 56, 126});
        c.ellipse(ox + 16, oy + 11.4f, 11.6f, 6.2f, {100, 92, 178});
        c.ellipse(ox + 12, oy + 9.4f, 4.2f, 2.3f, {150, 144, 224});
        c.disc(ox + 9, oy + 13, 1.9f, {150, 242, 246});
        c.disc(ox + 18, oy + 9, 2.1f, {174, 252, 252});
        c.disc(ox + 23, oy + 14, 1.7f, {140, 234, 240});
        c.disc(ox + 14.5f, oy + 15.5f, 1.3f, {198, 255, 252});
    } break;
    default: {
        if (itemIsPlaceable(uint16_t(item))) {
            const BlockDef& d = bd;
            if (d.plant || !d.opaque) drawFlatTile(c, terrain, ox, oy, d.side);
            else drawIsoCube(c, terrain, ox, oy, d.top, d.side);
        }
        break;
    }
    }
}

void drawSpecialIcon(Canvas& c, int ox, int oy, int icon) {
    RGBA CLEAR{0, 0, 0, 0};
    auto clear = [&]() { for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) c.px(ox + x, oy + y, CLEAR); };
    clear();
    switch (icon) {
    case ICON_SEVE: {
        // Goutte de Sève turquoise
        c.disc(ox + 16, oy + 20, 9.0f, {30, 130, 150});
        c.line(ox + 16, oy + 5, ox + 9.5f, oy + 20, 4.6f, {30, 130, 150});
        c.line(ox + 16, oy + 5, ox + 22.5f, oy + 20, 4.6f, {30, 130, 150});
        c.disc(ox + 16, oy + 20, 7.6f, {54, 190, 206});
        c.ellipse(ox + 16, oy + 21, 4.6f, 6.2f, {70, 212, 224});
        c.disc(ox + 12.5f, oy + 17, 2.4f, {196, 248, 250});
        c.disc(ox + 19, oy + 24, 1.6f, {38, 150, 172});
    } break;
    case ICON_HEART: {
        c.disc(ox + 11, oy + 12, 6.4f, {84, 20, 32});
        c.disc(ox + 21, oy + 12, 6.4f, {84, 20, 32});
        auto heartTri = [&]() {
            for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
                float px_ = x + 0.5f, py_ = y + 0.5f;
                if (py_ >= 11 && py_ <= 29 && (px_ >= 4 + (py_ - 11) * 0.44f) && (px_ <= 28 - (py_ - 11) * 0.44f)) c.px(ox + x, oy + y, {84, 20, 32});
            }
        };
        heartTri();
        c.disc(ox + 11.5f, oy + 12.5f, 5.2f, {226, 58, 74});
        c.disc(ox + 20.5f, oy + 12.5f, 5.2f, {226, 58, 74});
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float px_ = x + 0.5f, py_ = y + 0.5f;
            if (py_ >= 12 && py_ <= 28 && (px_ >= 6.2f + (py_ - 12) * 0.44f) && (px_ <= 25.8f - (py_ - 12) * 0.44f)) c.px(ox + x, oy + y, {226, 58, 74});
        }
        c.disc(ox + 9.5f, oy + 11, 2.2f, {255, 170, 170});
        c.disc(ox + 12, oy + 9, 1.2f, {255, 220, 220});
    } break;
    case ICON_FOOD: {
        // Cuissot doré
        c.ellipse(ox + 18, oy + 13, 8.6f, 7.0f, {110, 54, 32});
        c.ellipse(ox + 17.6f, oy + 12.6f, 7.4f, 5.8f, {202, 124, 62});
        c.ellipse(ox + 15, oy + 10.6f, 3.6f, 2.2f, {248, 194, 112});
        c.line(ox + 12, oy + 18, ox + 5.5f, oy + 25, 3.4f, {234, 226, 210});
        c.disc(ox + 5, oy + 25.5f, 2.5f, {246, 240, 224});
        c.disc(ox + 7, oy + 27.5f, 2.2f, {246, 240, 224});
    } break;
    case ICON_SUN: {
        c.disc(ox + 16, oy + 16, 6.8f, {255, 214, 96});
        c.disc(ox + 16, oy + 16, 5.0f, {255, 240, 160});
        c.disc(ox + 14, oy + 14, 1.8f, {255, 252, 224});
        for (int k = 0; k < 8; ++k) {
            float a = k * PI / 4.0f;
            c.line(ox + 16 + std::cos(a) * 9.0f, oy + 16 + std::sin(a) * 9.0f, ox + 16 + std::cos(a) * 13.0f, oy + 16 + std::sin(a) * 13.0f, 1.9f, {255, 204, 84});
        }
    } break;
    case ICON_MOON: {
        c.disc(ox + 15, oy + 16, 11.0f, {202, 222, 246});
        c.disc(ox + 15, oy + 16, 9.6f, {226, 238, 252});
        c.eraseDisc(ox + 21.5f, oy + 12.5f, 8.8f);
        // éclairer le croissant avec un liseré
        c.disc(ox + 23, oy + 10.5f, 2.0f, {150, 184, 228});
        c.disc(ox + 14.5f, oy + 12.5f, 2.2f, {178, 204, 238});
    } break;
    case ICON_PICK: {
        c.line(ox + 8, oy + 26, ox + 21, oy + 8, 2.8f, {108, 72, 42});
        c.line(ox + 8, oy + 26, ox + 21, oy + 8, 1.4f, {170, 122, 72});
        c.line(ox + 7, oy + 13, ox + 16, oy + 5, 3.2f, {154, 162, 176});
        c.line(ox + 16, oy + 5, ox + 27, oy + 12, 3.2f, {154, 162, 176});
        c.line(ox + 8, oy + 11, ox + 16, oy + 4, 1.3f, {226, 234, 244});
        c.line(ox + 17, oy + 4, ox + 26, oy + 10, 1.3f, {226, 234, 244});
    } break;
    case ICON_SWORD: {
        c.line(ox + 8, oy + 25, ox + 24, oy + 5, 3.6f, {60, 68, 86});
        c.line(ox + 8, oy + 25, ox + 24, oy + 5, 2.2f, {192, 204, 224});
        c.line(ox + 9, oy + 24, ox + 23, oy + 6, 0.9f, {240, 246, 255});
        c.line(ox + 6, oy + 18, ox + 14, oy + 26, 2.6f, {214, 168, 72});
        c.line(ox + 4, oy + 28, ox + 9, oy + 23, 3.0f, {112, 74, 42});
        c.disc(ox + 4.5f, oy + 28, 2.4f, {224, 178, 82});
    } break;
    case ICON_ARMOR: {
        // Plastron
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float px_ = x + 0.5f, py_ = y + 0.5f;
            bool body = py_ >= 8 && py_ <= 27 && (px_ >= 9 - (py_ - 8) * 0.16f) && (px_ <= 23 + (py_ - 8) * 0.16f);
            bool collar = py_ >= 5 && py_ <= 8 && ((px_ >= 10 && px_ <= 13) || (px_ >= 19 && px_ <= 22));
            if (body && !(py_ < 10 && px_ > 12.5f && px_ < 19.5f)) c.px(ox + x, oy + y, {44, 72, 96});
            if ((body || collar) && (px_ >= 10.5f - (py_ - 8) * 0.1f) && px_ <= 21.5f + (py_ - 8) * 0.1f && py_ >= 9 && py_ <= 25 && !(py_ < 11 && px_ > 13 && px_ < 19)) c.px(ox + x, oy + y, {110, 190, 206});
        }
        c.line(ox + 16, oy + 11, ox + 16, oy + 25, 1.2f, {36, 92, 118});
        c.line(ox + 10, oy + 17, ox + 22, oy + 17, 1.0f, {36, 92, 118});
        c.line(ox + 12, oy + 13, ox + 15, oy + 13, 0.9f, {196, 240, 246});
        c.line(ox + 18, oy + 13, ox + 21, oy + 13, 0.9f, {160, 224, 238});
    } break;
    case ICON_LOGO: {
        // Emblème : anneaux d'écho et pousse
        c.disc(ox + 16, oy + 16, 13.0f, {20, 76, 92});
        c.disc(ox + 16, oy + 16, 11.4f, {28, 128, 142});
        for (int r = 0; r < 3; ++r) {
            float rad = 4.0f + r * 3.2f;
            for (int a = 0; a < 360; a += 3) {
                float ar = a * DEG;
                if (a > 200 && a < 340) continue;
                c.px(ox + int(16 + std::cos(ar) * rad), oy + int(16 + std::sin(ar) * rad), r == 2 ? RGBA{220, 252, 248} : RGBA{110, 224, 232});
            }
        }
        c.line(ox + 16, oy + 20, ox + 16, oy + 11, 1.6f, {86, 190, 120});
        c.ellipse(ox + 12.6f, oy + 12.5f, 3.4f, 1.9f, {116, 222, 134});
        c.ellipse(ox + 19.4f, oy + 12.0f, 3.4f, 1.9f, {140, 236, 150});
        c.disc(ox + 16, oy + 9.4f, 1.9f, {246, 214, 96});
    } break;
    case ICON_FILAMENT: {
        c.disc(ox + 8, oy + 22, 4.2f, {190, 246, 248});
        c.disc(ox + 24, oy + 10, 4.2f, {190, 246, 248});
        c.disc(ox + 8, oy + 22, 2.2f, {60, 188, 206});
        c.disc(ox + 24, oy + 10, 2.2f, {60, 188, 206});
        c.line(ox + 8, oy + 22, ox + 16, oy + 10, 1.4f, {96, 214, 226});
        c.line(ox + 16, oy + 10, ox + 24, oy + 10, 1.4f, {96, 214, 226});
        c.line(ox + 12, oy + 6, ox + 20, oy + 20, 1.0f, {70, 150, 180});
    } break;
    case ICON_SACK: {
        c.ellipse(ox + 16, oy + 20, 10.0f, 8.4f, {96, 66, 42});
        c.ellipse(ox + 16, oy + 20, 8.4f, 7.0f, {172, 124, 74});
        c.ellipse(ox + 13, oy + 16, 4.4f, 3.0f, {212, 168, 104});
        c.rect(ox + 12, oy + 7, ox + 20, oy + 12, {120, 84, 50});
        c.line(ox + 11, oy + 12, ox + 21, oy + 12, 1.6f, {84, 190, 190});
        c.line(ox + 12, oy + 9, ox + 8, oy + 5, 1.6f, {160, 118, 70});
        c.line(ox + 20, oy + 9, ox + 24, oy + 5, 1.6f, {160, 118, 70});
    } break;
    case ICON_PAUSE: {
        c.rect(ox + 8, oy + 7, ox + 13, oy + 25, {236, 246, 250});
        c.rect(ox + 19, oy + 7, ox + 24, oy + 25, {236, 246, 250});
        c.rect(ox + 9, oy + 8, ox + 10, oy + 24, {150, 214, 226});
        c.rect(ox + 20, oy + 8, ox + 21, oy + 24, {150, 214, 226});
    } break;
    case ICON_LOCK: {
        // Anneau
        for (int a = 180; a <= 360; a += 4) {
            float ar = a * DEG;
            c.disc(ox + 16 + std::cos(ar) * 6.2f, oy + 14 + std::sin(ar) * 6.2f, 1.8f, {176, 186, 200});
        }
        c.rect(ox + 9, oy + 14, ox + 10, oy + 19, {176, 186, 200});
        c.rect(ox + 22, oy + 14, ox + 23, oy + 19, {176, 186, 200});
        c.rect(ox + 6, oy + 17, ox + 26, oy + 27, {90, 100, 120});
        c.rect(ox + 7, oy + 18, ox + 25, oy + 26, {200, 170, 82});
        c.disc(ox + 16, oy + 21.5f, 2.0f, {70, 54, 30});
        c.rect(ox + 15, oy + 22, ox + 17, oy + 25, {70, 54, 30});
    } break;
    case ICON_BOOK: {
        c.rect(ox + 6, oy + 6, ox + 26, oy + 26, {40, 72, 92});
        c.rect(ox + 8, oy + 8, ox + 24, oy + 24, {224, 232, 226});
        c.rect(ox + 8, oy + 8, ox + 11, oy + 24, {150, 112, 70});
        for (int k = 0; k < 4; ++k) c.line(ox + 14, oy + 11 + k * 3.4f, ox + 22, oy + 11 + k * 3.4f, 0.7f, {112, 128, 136});
        c.rect(ox + 15, oy + 19, ox + 20, oy + 22, {70, 188, 200});
    } break;
    case ICON_DROP: {
        // Flocon de givre (froid lunaire)
        for (int k = 0; k < 3; ++k) {
            float a = k * PI / 3.0f + PI / 2.0f;
            float dx = std::cos(a), dy = std::sin(a);
            c.line(ox + 16 - dx * 11, oy + 16 - dy * 11, ox + 16 + dx * 11, oy + 16 + dy * 11, 1.7f, {128, 212, 246});
            for (int s = -1; s <= 1; s += 2) {
                float bx = 16 + dx * 6.5f * s, by = 16 + dy * 6.5f * s;
                float a2 = a + 0.9f * s, a3 = a - 0.9f * s;
                c.line(ox + bx, oy + by, ox + bx + std::cos(a2) * 4.2f, oy + by + std::sin(a2) * 4.2f, 1.2f, {196, 238, 255});
                c.line(ox + bx, oy + by, ox + bx + std::cos(a3) * 4.2f, oy + by + std::sin(a3) * 4.2f, 1.2f, {196, 238, 255});
            }
        }
        c.disc(ox + 16, oy + 16, 2.4f, {236, 252, 255});
    } break;
    case ICON_STAR: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float dx = std::fabs(x + 0.5f - 16.0f), dy = std::fabs(y + 0.5f - 16.0f);
            float v = std::sqrt(dx * dy) + (dx + dy) * 0.32f;
            if (v < 5.4f) c.px(ox + x, oy + y, v < 3.0f ? RGBA{255, 250, 214} : RGBA{250, 216, 110});
        }
    } break;
    case ICON_ARROW: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float fx = x + 0.5f, fy = y + 0.5f;
            if (fx >= 5 && fx <= 19 && std::fabs(fy - 16) <= 3.2f) c.px(ox + x, oy + y, {236, 246, 250});
            if (fx >= 16 && fx <= 27) {
                float w = (27.0f - fx) * 0.95f;
                if (std::fabs(fy - 16) <= w) c.px(ox + x, oy + y, {236, 246, 250});
            }
        }
    } break;
    case ICON_CROSS: {
        c.line(ox + 8, oy + 8, ox + 24, oy + 24, 2.8f, {240, 92, 92});
        c.line(ox + 24, oy + 8, ox + 8, oy + 24, 2.8f, {240, 92, 92});
    } break;
    case ICON_ELAN: {
        // Spirale d'Élan
        for (int a = 0; a < 760; a += 2) {
            float t = a / 760.0f;
            float ang = a * DEG * 0.5f;
            float rad = 2.0f + t * 10.5f;
            c.disc(ox + 16 + std::cos(ang) * rad, oy + 16 + std::sin(ang) * rad, 1.5f, {int(lerpf(150, 236, t)), int(lerpf(236, 252, t)), 252});
        }
        c.disc(ox + 16, oy + 16, 2.6f, {255, 255, 255});
    } break;
    case ICON_GEAR: {
        for (int k = 0; k < 8; ++k) {
            float a = k * PI / 4.0f;
            c.line(ox + 16 + std::cos(a) * 7, oy + 16 + std::sin(a) * 7, ox + 16 + std::cos(a) * 12.5f, oy + 16 + std::sin(a) * 12.5f, 2.6f, {188, 204, 218});
        }
        c.disc(ox + 16, oy + 16, 8.8f, {188, 204, 218});
        c.disc(ox + 16, oy + 16, 4.2f, RGBA{0, 0, 0, 0});
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float dx = x + 0.5f - 16, dy = y + 0.5f - 16;
            float r = std::sqrt(dx * dx + dy * dy);
            if (r < 4.4f) c.px(ox + x, oy + y, {40, 54, 68});
        }
    } break;
    case ICON_EYE: {
        for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) {
            float fx = (x + 0.5f - 16) / 12.0f, fy = (y + 0.5f - 16) / 7.5f;
            float v = fx * fx + std::fabs(fy) * std::fabs(fy) - std::sqrt(fx * fx + 1e-6f) * 0.0f;
            float shape = std::sqrt(fx * fx) + std::fabs(fy) - 1.0f;
            if (shape < 0 && (fx * fx + fy * fy * 0.8f) < 0.86f) c.px(ox + x, oy + y, {228, 240, 246});
            (void)v;
        }
        c.disc(ox + 16, oy + 16, 5.2f, {42, 152, 172});
        c.disc(ox + 16, oy + 16, 3.0f, {18, 30, 44});
        c.disc(ox + 14.4f, oy + 14.2f, 1.3f, {255, 255, 255});
    } break;
    case ICON_HAND: {
        c.ellipse(ox + 16, oy + 19, 7.4f, 7.6f, {224, 178, 132});
        for (int k = 0; k < 4; ++k) {
            float fx = 9.5f + k * 4.2f;
            c.line(ox + fx, oy + 15, ox + fx - 0.6f + k * 0.3f, oy + 5.5f + std::fabs(k - 1.5f) * 1.4f, 1.9f, {232, 188, 142});
            c.disc(ox + fx - 0.6f + k * 0.3f, oy + 5.5f + std::fabs(k - 1.5f) * 1.4f, 1.4f, {244, 206, 164});
        }
        c.line(ox + 9, oy + 19, ox + 4.5f, oy + 15, 2.2f, {224, 178, 132});
        c.line(ox + 16, oy + 26, ox + 16, oy + 29, 4.0f, {90, 152, 160});
    } break;
    default: break;
    }
}

} // namespace

void buildTerrainAtlas(TextureData& out) {
    out.resize(ATLAS_SIZE, ATLAS_SIZE);
    Canvas c(out);
    for (int t = 0; t < TILE_COUNT; ++t) {
        int tx = t & 7, ty = (t >> 3) & 7;
        paintTile(c, tx * TILE_PX, ty * TILE_PX, t);
    }
    // Tuiles inutilisées : motif damier sombre neutre
    for (int t = TILE_COUNT; t < 64; ++t) {
        int ox = (t & 7) * TILE_PX, oy = ((t >> 3) & 7) * TILE_PX;
        for (int y = 0; y < TILE_PX; ++y) for (int x = 0; x < TILE_PX; ++x)
            c.px(ox + x, oy + y, ((x / 8 + y / 8) & 1) ? RGBA{40, 44, 56} : RGBA{58, 62, 78});
    }
}

void buildItemAtlas(TextureData& out) {
    out.resize(ATLAS_SIZE, ATLAS_SIZE);
    TextureData terrain;
    buildTerrainAtlas(terrain);
    Canvas c(out);
    for (int i = 0; i < 64; ++i) {
        int ox = (i & 7) * 32, oy = ((i >> 3) & 7) * 32;
        if (i > 0 && i < ITEM_COUNT) {
            uint16_t item = uint16_t(i);
            const ItemDef& idef = itemDef(item);
            const BlockDef& bdef = blockDef(idef.placeBlock);
            drawItemIcon(c, terrain, ox, oy, i, bdef);
        } else if (i >= 48) {
            drawSpecialIcon(c, ox, oy, i);
        } else if (i >= ICON_ARROW) {
            int carrier = -1;
            // Icônes d'objets déportées (cellules 41..47) : on retrouve l'objet dont l'icône pointe ici.
            for (int k = 1; k < ITEM_COUNT && carrier < 0; ++k) if (itemDef(uint16_t(k)).icon == i) carrier = k;
            if (carrier > 0) drawItemIcon(c, terrain, ox, oy, carrier, blockDef(itemDef(uint16_t(carrier)).placeBlock));
            else drawSpecialIcon(c, ox, oy, i);
        } else {
            for (int y = 0; y < 32; ++y) for (int x = 0; x < 32; ++x) c.px(ox + x, oy + y, {0, 0, 0, 0});
        }
    }
}

} // namespace aetheria

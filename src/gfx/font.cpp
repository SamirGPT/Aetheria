#include "font.hpp"
#include "../core/math.hpp"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

namespace aetheria {
namespace {

struct Pt { float x, y; };
struct Seg { Pt a, b; };

// Alphabet majuscule « squelette » dans une grille logique 5x7 (x: 0..4, y: 0..6, y vers le bas).
// Chaque glyphe = une ou plusieurs polylignes séparées par '/', points "x,y" séparés par des espaces.
static const char* kUpper[26] = {
    "0,6 0,1 1,0 3,0 4,1 4,6/0.4,4 3.6,4",                       // A
    "0,0 0,6 3,6/0,0 3,0 4,1 4,2 3,3 0,3/0,3 3,3 4,4 4,5 3,6",   // B
    "4,1 3,0 1,0 0,1 0,5 1,6 3,6 4,5",                           // C
    "0,0 0,6 2,6 4,4 4,2 2,0 0,0",                               // D
    "4,0 0,0 0,6 4,6/0,3 3,3",                                   // E
    "4,0 0,0 0,6/0,3.2 3,3.2",                                   // F
    "4,1 3,0 1,0 0,1 0,5 1,6 3,6 4,5 4,3 2,3",                   // G
    "0,0 0,6/4,0 4,6/0,3 4,3",                                   // H
    "1,0 3,0/2,0 2,6/1,6 3,6",                                   // I
    "0,0 4,0/4,0 4,5 3,6 1,6 0,5",                               // J
    "0,0 0,6/4,0 0,3.4/1.6,2.4 4,6",                             // K
    "0,0 0,6 4,6",                                               // L
    "0,6 0,0 2,3 4,0 4,6",                                       // M
    "0,6 0,0 4,6 4,0",                                           // N
    "1,0 3,0 4,1 4,5 3,6 1,6 0,5 0,1 1,0",                       // O
    "0,6 0,0 3,0 4,1 4,2 3,3 0,3",                               // P
    "1,0 3,0 4,1 4,5 3,6 1,6 0,5 0,1 1,0/2.2,4.4 4.4,6.6",       // Q
    "0,6 0,0 3,0 4,1 4,2 3,3 0,3/2,3 4,6",                       // R
    "4,1 3,0 1,0 0,1 0,2 1,3 3,3 4,4 4,5 3,6 1,6 0,5",           // S
    "0,0 4,0/2,0 2,6",                                           // T
    "0,0 0,5 1,6 3,6 4,5 4,0",                                   // U
    "0,0 2,6 4,0",                                               // V
    "0,0 1,6 2,3 3,6 4,0",                                       // W
    "0,0 4,6/4,0 0,6",                                           // X
    "0,0 2,3 4,0/2,3 2,6",                                       // Y
    "0,0 4,0 0,6 4,6",                                           // Z
};

static const char* kDigit[10] = {
    "1,0 3,0 4,1 4,5 3,6 1,6 0,5 0,1 1,0/1.2,4.6 2.8,1.6",       // 0
    "1,1 2,0 2,6/1,6 3,6",                                       // 1
    "0,1 1,0 3,0 4,1 4,2 0,6 4,6",                               // 2
    "0,0 4,0 2,3 3,3 4,4 4,5 3,6 1,6 0,5",                       // 3
    "3,6 3,0 0,4 4,4",                                           // 4
    "4,0 0,0 0,3 3,3 4,4 4,5 3,6 1,6 0,5",                       // 5
    "3,0 1,0 0,1 0,5 1,6 3,6 4,5 4,4 3,3 0,3",                   // 6
    "0,0 4,0 1.5,6",                                             // 7
    "1,0 3,0 4,1 4,2 3,3 1,3 0,2 0,1 1,0/1,3 0,4 0,5 1,6 3,6 4,5 4,4 3,3", // 8
    "4,3 1,3 0,2 0,1 1,0 3,0 4,1 4,5 3,6 1,6",                   // 9
};

struct PunctDef { char ch; const char* strokes; };
static const PunctDef kPunct[] = {
    {'!', "2,0 2,4/2,5.7 2,6"},
    {'"', "1,0 1,2/3,0 3,2"},
    {'#', "1,0 1,6/3,0 3,6/0,2 4,2/0,4 4,4"},
    {'$', "3.6,1 2.8,0.2 1.2,0.4 0.6,1.4 1.4,2.6 2.6,3.2 3.6,4.2 3,5.6 1.2,5.8 0.4,5/2,0 2,6"},
    {'%', "0,6 4,0/0,0.8 0,1.8 1,1.8 1,0.8 0,0.8/3,4.4 3,5.4 4,5.4 4,4.4 3,4.4"},
    {'&', "4,6 1,1.6 1.4,0.4 2.6,0.2 3,1.2 2.2,2.6 0.4,4.2 0.4,5.4 1.4,6 2.8,5.6 4,4.2"},
    {'\'', "2,0 1.6,2"},
    {'(', "3,0 1.6,1.4 1.2,3 1.6,4.6 3,6"},
    {')', "1,0 2.4,1.4 2.8,3 2.4,4.6 1,6"},
    {'*', "2,0.6 2,3.4/0.8,1.2 3.2,2.8/3.2,1.2 0.8,2.8"},
    {'+', "2,1.4 2,4.6/0.4,3 3.6,3"},
    {',', "2,5 2,6/2,6 1.2,6.8"},
    {'-', "0.6,3 3.4,3"},
    {'.', "2,5.4 2,6"},
    {'/', "0,6 4,0"},
    {':', "2,1.8 2,2.4/2,5 2,5.6"},
    {';', "2,1.8 2,2.4/2,5 2,6/2,6 1.2,6.8"},
    {'<', "3.6,0.8 0.6,3 3.6,5.2"},
    {'=', "0.4,2.2 3.6,2.2/0.4,3.8 3.6,3.8"},
    {'>', "0.4,0.8 3.4,3 0.4,5.2"},
    {'?', "0,1 1,0 3,0 4,1 4,2 2,3.4 2,4.2/2,5.6 2,6"},
    {'@', "3.6,4.6 2.6,4 2.4,2.4 3.2,1.8 3.8,2.6 3.8,4.4/3.8,4.4 4,5.2/4,5.2 2.8,6 1.2,5.8 0.2,4.4 0.2,2 1.2,0.4 3,0.2 4.4,1"},
    {'[', "3,0 1.4,0 1.4,6 3,6"},
    {'\\', "0,0 4,6"},
    {']', "1,0 2.6,0 2.6,6 1,6"},
    {'^', "1,2 2,0.6 3,2"},
    {'_', "0,6 4,6"},
    {'`', "1.6,0 2.8,1.4"},
    {'{', "3.2,0 2,0.8 2,2.4 1.2,3 2,3.6 2,5.2 3.2,6"},
    {'|', "2,0 2,6"},
    {'}', "0.8,0 2,0.8 2,2.4 2.8,3 2,3.6 2,5.2 0.8,6"},
    {'~', "0.4,3.4 1.2,2.4 2,3 2.8,3.6 3.6,2.6"},
};

// Table des caractères accentués français : (Unicode, caractère de base, accent, majuscule ?)
// mark: 1=aigu, 2=grave, 3=circonflexe, 4=tréma, 5=cédille
struct AccentDef { uint32_t cp; char base; uint8_t mark; uint8_t upper; };
static const AccentDef kAccents[] = {
    {0x00E9, 'e', 1, 0}, {0x00E8, 'e', 2, 0}, {0x00EA, 'e', 3, 0}, {0x00EB, 'e', 4, 0},
    {0x00E0, 'a', 2, 0}, {0x00E2, 'a', 3, 0}, {0x00E7, 'c', 5, 0}, {0x00EE, 'i', 3, 0}, {0x00EF, 'i', 4, 0},
    {0x00F4, 'o', 3, 0}, {0x00F6, 'o', 4, 0}, {0x00F9, 'u', 2, 0}, {0x00FB, 'u', 3, 0}, {0x00FC, 'u', 4, 0},
    {0x00FF, 'y', 4, 0}, {0x0153, 'o', 4, 0},
    {0x00C9, 'e', 1, 1}, {0x00C8, 'e', 2, 1}, {0x00CA, 'e', 3, 1}, {0x00CB, 'e', 4, 1},
    {0x00C0, 'a', 2, 1}, {0x00C2, 'a', 3, 1}, {0x00C7, 'c', 5, 1}, {0x00CE, 'i', 3, 1}, {0x00CF, 'i', 4, 1},
    {0x00D4, 'o', 3, 1}, {0x00D6, 'o', 4, 1}, {0x00D9, 'u', 2, 1}, {0x00DB, 'u', 3, 1}, {0x00DC, 'u', 4, 1},
    {0x0152, 'o', 4, 1},
};
constexpr int ACCENT_CELL_BASE = 128;
static const int kAccentCount = int(sizeof(kAccents) / sizeof(kAccents[0]));

// Caractères spéciaux hors table d'accents (ronds, tirets, guillemets…), cellules 160+.
struct SpecialDef { uint32_t cp; int slot; };
static const SpecialDef kSpecials[] = {
    {0x00B0, 0}, {0x2022, 1}, {0x2026, 2}, {0x2014, 3}, {0x2019, 4}, {0x00AB, 5}, {0x00BB, 6},
};
constexpr int SPECIAL_CELL_BASE = 160;

struct GlyphSource { std::vector<Seg> segs; uint8_t mark = 0; };

static std::unordered_map<uint32_t, GlyphSource>& sourceTable() {
    static std::unordered_map<uint32_t, GlyphSource> table;
    static bool init = false;
    if (init) return table;
    init = true;
    auto parse = [](const char* text, std::vector<Seg>& out) {
        const char* p = text;
        Pt prev{};
        bool havePrev = false;
        while (*p) {
            if (*p == '/') { havePrev = false; ++p; continue; }
            if (*p == ' ') { ++p; continue; }
            char* end = nullptr;
            float x = std::strtof(p, &end);
            if (end == p) { ++p; continue; }
            if (*end == ',') ++end;
            float y = std::strtof(end, &end);
            p = end;
            Pt cur{x, y};
            if (havePrev) out.push_back({prev, cur});
            prev = cur; havePrev = true;
        }
    };
    for (int i = 0; i < 26; ++i) {
        GlyphSource g; parse(kUpper[i], g.segs); table[uint32_t('A' + i)] = g;
        table[uint32_t('a' + i)] = g;
    }
    for (int i = 0; i < 10; ++i) { GlyphSource g; parse(kDigit[i], g.segs); table[uint32_t('0' + i)] = g; }
    for (const auto& pd : kPunct) {
        GlyphSource g; parse(pd.strokes, g.segs); table[uint32_t(uint8_t(pd.ch))] = g;
    }
    return table;
}

void rasterizeCell(std::vector<uint8_t>& atlas, int cell, const std::vector<Seg>& deviceSegs) {
    if (cell < 0 || cell >= FONT_CELLS) return;
    int cx = (cell % FONT_COLS) * FONT_CELL_W;
    int cy = (cell / FONT_COLS) * FONT_CELL_H;
    int stride = FONT_COLS * FONT_CELL_W;
    for (int py = 0; py < FONT_CELL_H; ++py) {
        for (int px = 0; px < FONT_CELL_W; ++px) {
            bool on = false;
            const int SS = 3;
            for (int sy = 0; sy < SS && !on; ++sy) for (int sx = 0; sx < SS && !on; ++sx) {
                // Les segments sont exprimés dans le repère local de la cellule (0..8, 0..10).
                float qx = px + (sx + 0.5f) / SS, qy = py + (sy + 0.5f) / SS;
                float best = 1e9f;
                for (const auto& s : deviceSegs) {
                    float dx = s.b.x - s.a.x, dy = s.b.y - s.a.y;
                    float len2 = dx * dx + dy * dy;
                    float t = len2 > 1e-9f ? ((qx - s.a.x) * dx + (qy - s.a.y) * dy) / len2 : 0.0f;
                    t = t < 0 ? 0 : (t > 1 ? 1 : t);
                    float ex = qx - (s.a.x + dx * t), ey = qy - (s.a.y + dy * t);
                    float d2 = ex * ex + ey * ey;
                    if (d2 < best) best = d2;
                }
                if (best <= 0.58f * 0.58f) on = true;
            }
            if (on) {
                uint8_t* p = &atlas[(size_t(cy + py) * stride + (cx + px)) * 4];
                p[0] = p[1] = p[2] = 255; p[3] = 255;
            }
        }
    }
}

void transformGlyph(const GlyphSource& g, bool lower, std::vector<Seg>& dev) {
    float sx = lower ? 1.04f : 1.12f;
    float sy = lower ? 0.72f : 0.93f;
    float tx = lower ? 1.5f : 1.15f;
    float ty = lower ? 3.9f : 2.35f;
    for (const auto& s : g.segs) {
        dev.push_back({{tx + s.a.x * sx, ty + s.a.y * sy}, {tx + s.b.x * sx, ty + s.b.y * sy}});
    }
}

void addAccentMark(std::vector<Seg>& dev, uint8_t mark) {
    switch (mark) {
        case 1: dev.push_back({{3.0f, 1.8f}, {4.6f, 0.4f}}); break;
        case 2: dev.push_back({{2.8f, 0.4f}, {4.4f, 1.8f}}); break;
        case 3: dev.push_back({{2.2f, 1.9f}, {3.6f, 0.4f}}); dev.push_back({{3.6f, 0.4f}, {5.0f, 1.9f}}); break;
        case 4: dev.push_back({{2.5f, 1.1f}, {2.9f, 1.1f}}); dev.push_back({{4.4f, 1.1f}, {4.8f, 1.1f}}); break;
        case 5: dev.push_back({{2.7f, 8.4f}, {3.7f, 8.8f}}); dev.push_back({{3.7f, 8.8f}, {3.2f, 9.7f}}); break;
        default: break;
    }
}

} // namespace

int fontGlyphIndex(uint32_t codepoint) {
    if (codepoint < 128) return int(codepoint);
    for (int i = 0; i < kAccentCount; ++i) if (kAccents[i].cp == codepoint) return ACCENT_CELL_BASE + i;
    for (const auto& s : kSpecials) if (s.cp == codepoint) return SPECIAL_CELL_BASE + s.slot;
    return '?';
}

void buildFontAtlas(TextureData& out) {
    out.resize(FONT_COLS * FONT_CELL_W, FONT_ROWS * FONT_CELL_H);
    auto& tbl = sourceTable();
    for (uint32_t cp = 32; cp < 128; ++cp) {
        auto it = tbl.find(cp);
        if (it == tbl.end()) continue;
        bool lower = (cp >= 'a' && cp <= 'z');
        std::vector<Seg> dev;
        transformGlyph(it->second, lower, dev);
        rasterizeCell(out.rgba, int(cp), dev);
    }
    for (int i = 0; i < kAccentCount; ++i) {
        const AccentDef& a = kAccents[i];
        auto it = tbl.find(uint32_t((a.upper ? 'A' : 'a') + (a.base - 'a')));
        if (it == tbl.end()) continue;
        std::vector<Seg> dev;
        transformGlyph(it->second, a.upper == 0, dev);
        addAccentMark(dev, a.mark);
        rasterizeCell(out.rgba, ACCENT_CELL_BASE + i, dev);
    }
    for (const auto& sp : kSpecials) {
        std::vector<Seg> dev;
        switch (sp.slot) {
            case 0: // °
                for (int k = 0; k < 8; ++k) {
                    float a0 = k * (2.0f * PI / 8.0f), a1 = (k + 1) * (2.0f * PI / 8.0f);
                    dev.push_back({{3.4f + std::cos(a0) * 1.15f, 2.4f + std::sin(a0) * 1.15f}, {3.4f + std::cos(a1) * 1.15f, 2.4f + std::sin(a1) * 1.15f}});
                }
                break;
            case 1: dev = {{{3.4f, 7.6f}, {3.45f, 7.65f}}}; break; // •
            case 2: dev = {{{1.2f, 7.8f}, {1.25f, 7.85f}}, {{3.4f, 7.8f}, {3.45f, 7.85f}}, {{5.6f, 7.8f}, {5.65f, 7.85f}}}; break; // …
            case 3: dev = {{{0.4f, 5.2f}, {6.6f, 5.2f}}}; break; // —
            case 4: dev = {{{4.2f, 0.6f}, {3.0f, 2.2f}}}; break; // ’
            case 5: dev = {{{4.0f, 1.2f}, {1.2f, 3.6f}}, {{1.2f, 3.6f}, {4.0f, 6.0f}}}; break; // «
            case 6: dev = {{{2.0f, 1.2f}, {4.8f, 3.6f}}, {{4.8f, 3.6f}, {2.0f, 6.0f}}}; break; // »
            default: break;
        }
        rasterizeCell(out.rgba, SPECIAL_CELL_BASE + sp.slot, dev);
    }
}

} // namespace aetheria

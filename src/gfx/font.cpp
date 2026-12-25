#include "font.hpp"
#include "../core/math.hpp"
#include <cmath>
#include <cstring>

namespace aetheria {
namespace {

// Police bitmap 5x9 (cellule 8x10) : capitales et chiffres sur 7 rangées,
// minuscules avec jambages sur 9 rangées. Chaque '#' est un pixel plein,
// ce qui donne des glyphes nets, lisibles et de vraies minuscules.
using GlyphRows = const char* const[9];

static const char* const kUpper[26][9] = {
    {".###.","#...#","#...#","#####","#...#","#...#","#...#","",""}, // A
    {"####.","#...#","#...#","####.","#...#","#...#","####.","",""}, // B
    {".####","#....","#....","#....","#....","#....",".####","",""}, // C
    {"####.","#...#","#...#","#...#","#...#","#...#","####.","",""}, // D
    {"#####","#....","#....","####.","#....","#....","#####","",""}, // E
    {"#####","#....","#....","####.","#....","#....","#....","",""}, // F
    {".####","#....","#....","#..##","#...#","#...#",".####","",""}, // G
    {"#...#","#...#","#...#","#####","#...#","#...#","#...#","",""}, // H
    {"#####","..#..","..#..","..#..","..#..","..#..","#####","",""}, // I
    {"..###","...#.","...#.","...#.","...#.","#..#.",".##..","",""}, // J
    {"#...#","#..#.","#.#..","##...","#.#..","#..#.","#...#","",""}, // K
    {"#....","#....","#....","#....","#....","#....","#####","",""}, // L
    {"#...#","##.##","#.#.#","#.#.#","#...#","#...#","#...#","",""}, // M
    {"#...#","##..#","#.#.#","#..##","#...#","#...#","#...#","",""}, // N
    {".###.","#...#","#...#","#...#","#...#","#...#",".###.","",""}, // O
    {"####.","#...#","#...#","####.","#....","#....","#....","",""}, // P
    {".###.","#...#","#...#","#...#","#.#.#","#..#.",".##.#","",""}, // Q
    {"####.","#...#","#...#","####.","#.#..","#..#.","#...#","",""}, // R
    {".####","#....","#....",".###.","....#","....#","####.","",""}, // S
    {"#####","..#..","..#..","..#..","..#..","..#..","..#..","",""}, // T
    {"#...#","#...#","#...#","#...#","#...#","#...#",".###.","",""}, // U
    {"#...#","#...#","#...#","#...#","#...#",".#.#.","..#..","",""}, // V
    {"#...#","#...#","#...#","#.#.#","#.#.#","##.##","#...#","",""}, // W
    {"#...#","#...#",".#.#.","..#..",".#.#.","#...#","#...#","",""}, // X
    {"#...#","#...#",".#.#.","..#..","..#..","..#..","..#..","",""}, // Y
    {"#####","....#","...#.","..#..",".#...","#....","#####","",""}, // Z
};

static const char* const kLower[26][9] = {
    {"","",".###.","....#",".####","#...#",".####","",""}, // a
    {"#....","#....","####.","#...#","#...#","#...#","####.","",""}, // b
    {"","",".####","#....","#....","#....",".####","",""}, // c
    {"....#","....#",".####","#...#","#...#","#...#",".####","",""}, // d
    {"","",".###.","#...#","#####","#....",".####","",""}, // e
    {"..##.","..#..","#####","..#..","..#..","..#..","..#..","",""}, // f
    {"","",".####","#...#","#...#",".####","....#","....#",".###."}, // g
    {"#....","#....","####.","#...#","#...#","#...#","#...#","",""}, // h
    {"..#..","","..#..","..#..","..#..","..#..","..#..","",""}, // i
    {"...#.","","...#.","...#.","...#.","...#.","...#.","#..#.",".##.."}, // j
    {"#....","#....","#..#.","#.#..","##...","#.#..","#..#.","",""}, // k
    {".##..","..#..","..#..","..#..","..#..","..#..",".####","",""}, // l
    {"","","##.#.","#.#.#","#.#.#","#.#.#","#.#.#","",""}, // m
    {"","","####.","#...#","#...#","#...#","#...#","",""}, // n
    {"","",".###.","#...#","#...#","#...#",".###.","",""}, // o
    {"","","####.","#...#","#...#","####.","#....","#....","#...."}, // p
    {"","",".####","#...#","#...#",".####","....#","....#","....#"}, // q
    {"","","#.##.","##..#","#....","#....","#....","",""}, // r
    {"","",".####","#....",".###.","....#","####.","",""}, // s
    {"..#..","..#..","#####","..#..","..#..","..#..","...##","",""}, // t
    {"","","#...#","#...#","#...#","#...#",".####","",""}, // u
    {"","","#...#","#...#","#...#",".#.#.","..#..","",""}, // v
    {"","","#...#","#...#","#.#.#","#.#.#",".#.#.","",""}, // w
    {"","","#...#",".#.#.","..#..",".#.#.","#...#","",""}, // x
    {"","","#...#","#...#","#...#",".####","....#","....#",".###."}, // y
    {"","","#####","...#.","..#..",".#...","#####","",""}, // z
};

static const char* const kDigit[10][9] = {
    {".###.","#...#","#..##","#.#.#","##..#","#...#",".###.","",""}, // 0
    {"..#..",".##..","..#..","..#..","..#..","..#..",".###.","",""}, // 1
    {".###.","#...#","....#","...#.","..#..",".#...","#####","",""}, // 2
    {"####.","....#","....#",".###.","....#","....#","####.","",""}, // 3
    {"...#.","..##.",".#.#.","#..#.","#####","...#.","...#.","",""}, // 4
    {"#####","#....","####.","....#","....#","#...#",".###.","",""}, // 5
    {".###.","#....","#....","####.","#...#","#...#",".###.","",""}, // 6
    {"#####","....#","...#.","..#..",".#...",".#...",".#...","",""}, // 7
    {".###.","#...#","#...#",".###.","#...#","#...#",".###.","",""}, // 8
    {".###.","#...#","#...#",".####","....#","....#",".###.","",""}, // 9
};

struct PunctGlyph { char ch; const char* rows[9]; };
static const PunctGlyph kPunct[] = {
    {'!', {"..#..","..#..","..#..","..#..","..#..","", "..#..","..#..",""}},
    {'"', {".#.#.",".#.#.","","","","","","",""}},
    {'#', {"", ".#.#.", ".#.#.", "#####", ".#.#.", "#####", ".#.#.", ".#.#.", ""}},
    {'$', {"..#..",".####","#.#..",".###.","..#.#","####.","..#..","",""}},
    {'%', {"##..#","##.#.","...#.","..#..",".#...",".#.##","#..##","",""}},
    {'&', {".###.","#...#","#..#.",".#...","#.#.#","#..#.",".##.#","",""}},
    {'\'', {"..#..","..#..",".#...","","","","","",""}},
    {'(', {"...#.","..#..",".#...",".#...",".#...","..#..","...#.","",""}},
    {')', {".#...","..#..","...#.","...#.","...#.","..#..",".#...","",""}},
    {'*', {"","..#..","#.#.#",".###.","#.#.#","..#..","","",""}},
    {'+', {"","..#..","..#..","#####","..#..","..#..","","",""}},
    {',', {"","","","","","","..#..","..#..",".#..."}},
    {'-', {"","","","#####","","","","",""}},
    {'.', {"","","","","","..#..","..#..","",""}},
    {'/', {"....#","....#","...#.","..#..",".#...","#....","#....","",""}},
    {':', {"","","..#..","..#..","","..#..","..#..","",""}},
    {';', {"","","..#..","..#..","","..#..","..#..",".#...",""}},
    {'<', {"","...#.","..#..",".#...","..#..","...#.","","",""}},
    {'=', {"","","#####","","#####","","","",""}},
    {'>', {"",".#...","..#..","...#.","..#..",".#...","","",""}},
    {'?', {".###.","#...#","....#","...#.","..#..","","..#..","..#..",""}},
    {'@', {".###.","#...#","#.###","#.#.#","#.###","#....",".###.","",""}},
    {'[', {"..##.","..#..","..#..","..#..","..#..","..#..","..##.","",""}},
    {'\\', {"#....","#....",".#...","..#..","...#.","....#","....#","",""}},
    {']', {".##..","..#..","..#..","..#..","..#..","..#..",".##..","",""}},
    {'^', {"..#..",".#.#.","#...#","","","","","",""}},
    {'_', {"","","","","","","","#####",""}},
    {'`', {".#...","..#..","","","","","","",""}},
    {'{', {"..##.","..#..","..#..",".#...","..#..","..#..","..##.","",""}},
    {'|', {"..#..","..#..","..#..","..#..","..#..","..#..","..#..","..#..","..#.."}},
    {'}', {".##..","..#..","..#..","...#.","..#..","..#..",".##..","",""}},
    {'~', {"","",".##.#","#.##.","","","","",""}},
};

// Accents : (Unicode, base, marque, majuscule ?) — marques : 1 aigu, 2 grave, 3 circonflexe, 4 tréma, 5 cédille.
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

struct SpecialDef { uint32_t cp; int slot; };
static const SpecialDef kSpecials[] = {
    {0x00B0, 0}, {0x2022, 1}, {0x2026, 2}, {0x2014, 3}, {0x2019, 4}, {0x00AB, 5}, {0x00BB, 6},
};
constexpr int SPECIAL_CELL_BASE = 160;

// Marques d'accent dessinées sur les rangées 0 et 1 (ou 7 et 8 pour la cédille).
struct MarkPixels { int row, col; };
static const MarkPixels kMarkAcute[]   = {{0, 3}, {1, 2}};
static const MarkPixels kMarkGrave[]   = {{0, 1}, {1, 2}};
static const MarkPixels kMarkCirc[]    = {{0, 2}, {1, 1}, {1, 3}};
static const MarkPixels kMarkTrema[]   = {{0, 1}, {0, 3}};
static const MarkPixels kMarkCedilla[] = {{7, 2}, {8, 2}, {8, 1}};

void setCellPixel(std::vector<uint8_t>& atlas, int cell, int x, int y, uint8_t v) {
    if (cell < 0 || cell >= FONT_CELLS || x < 0 || x >= FONT_CELL_W || y < 0 || y >= FONT_CELL_H) return;
    int cx = (cell % FONT_COLS) * FONT_CELL_W;
    int cy = (cell / FONT_COLS) * FONT_CELL_H;
    int stride = FONT_COLS * FONT_CELL_W;
    uint8_t* p = &atlas[(size_t(cy + y) * stride + (cx + x)) * 4];
    p[0] = p[1] = p[2] = 255; p[3] = v;
}

void drawGlyph(std::vector<uint8_t>& atlas, int cell, const char* const* rows, int shiftY) {
    if (cell < 0 || cell >= FONT_CELLS) return;
    // Efface la cellule puis peint les pixels du glyphe.
    for (int y = 0; y < FONT_CELL_H; ++y) for (int x = 0; x < FONT_CELL_W; ++x) setCellPixel(atlas, cell, x, y, 0);
    bool lit[9][5] = {};
    for (int r = 0; r < 9; ++r) {
        const char* line = rows[r];
        if (!line) continue;
        for (int c = 0; c < 5 && line[c]; ++c) lit[r][c] = (line[c] == '#');
    }
    for (int r = 0; r < 9; ++r) {
        int y = r + 1 + shiftY; // marge haute d'un pixel
        for (int c = 0; c < 5; ++c) {
            if (!lit[r][c]) continue;
            // Épaissit les traits d'un pixel vers la gauche : police plus grasse, sans élargir l'avance.
            if (c > 0) setCellPixel(atlas, cell, c, y, 255); // pixel gauche (colonne c-1)
            setCellPixel(atlas, cell, c + 1, y, 255);
        }
    }
}

void drawMark(std::vector<uint8_t>& atlas, int cell, uint8_t mark, int shiftY) {
    const MarkPixels* px = nullptr; int n = 0;
    switch (mark) {
        case 1: px = kMarkAcute; n = int(sizeof(kMarkAcute) / sizeof(kMarkAcute[0])); break;
        case 2: px = kMarkGrave; n = int(sizeof(kMarkGrave) / sizeof(kMarkGrave[0])); break;
        case 3: px = kMarkCirc; n = int(sizeof(kMarkCirc) / sizeof(kMarkCirc[0])); break;
        case 4: px = kMarkTrema; n = int(sizeof(kMarkTrema) / sizeof(kMarkTrema[0])); break;
        case 5: px = kMarkCedilla; n = int(sizeof(kMarkCedilla) / sizeof(kMarkCedilla[0])); break;
        default: break;
    }
    for (int i = 0; i < n; ++i) {
        // La cédille reste sous la ligne de base ; les autres accents occupent les rangées 1 et 2.
        int y = px[i].row + 1;
        setCellPixel(atlas, cell, px[i].col + 1, y, 255);
    }
    (void)shiftY;
}

const char* const* punctRows(char ch) {
    for (const auto& p : kPunct) if (p.ch == ch) return p.rows;
    return nullptr;
}

void drawSpecial(std::vector<uint8_t>& atlas, int cell, int slot) {
    for (int y = 0; y < FONT_CELL_H; ++y) for (int x = 0; x < FONT_CELL_W; ++x) setCellPixel(atlas, cell, x, y, 0);
    auto put = [&](int x, int y) { setCellPixel(atlas, cell, x + 1, y + 1, 255); };
    switch (slot) {
        case 0: // degré
            put(2, 1); put(3, 1); put(1, 2); put(4, 2); put(1, 3); put(4, 3); put(2, 4); put(3, 4);
            break;
        case 1: // puce
            put(2, 4); put(3, 4); put(2, 5); put(3, 5);
            break;
        case 2: // points de suspension
            for (int c : {0, 2, 4}) { put(c, 5); put(c, 6); }
            break;
        case 3: // tiret cadratin
            for (int c = 0; c < 5; ++c) put(c, 4);
            break;
        case 4: // apostrophe typographique
            put(3, 1); put(2, 2); put(2, 3);
            break;
        case 5: // guillemet ouvrant «
            put(1, 2); put(3, 2); put(0, 3); put(2, 3); put(1, 4); put(3, 4); put(0, 5); put(2, 5); put(1, 6); put(3, 6);
            break;
        case 6: // guillemet fermant »
            put(1, 2); put(3, 2); put(2, 3); put(4, 3); put(1, 4); put(3, 4); put(2, 5); put(4, 5); put(1, 6); put(3, 6);
            break;
        default: break;
    }
}

// Ligature œ : « o » complet dont le flanc droit porte la barre du « e ».
static const char* const kOeRows[9] = {
    "","",
    ".###.",
    "#...#",
    "#.###",
    "#...#",
    ".###.",
    "",""
};

} // namespace

int fontGlyphIndex(uint32_t codepoint) {
    if (codepoint < 128) return int(codepoint);
    for (int i = 0; i < kAccentCount; ++i) if (kAccents[i].cp == codepoint) return ACCENT_CELL_BASE + i;
    for (const auto& s : kSpecials) if (s.cp == codepoint) return SPECIAL_CELL_BASE + s.slot;
    return '?';
}

void buildFontAtlas(TextureData& out) {
    out.resize(FONT_COLS * FONT_CELL_W, FONT_ROWS * FONT_CELL_H);
    for (auto& v : out.rgba) v = 0;
    for (uint32_t cp = 32; cp < 127; ++cp) {
        int cell = int(cp);
        if (cp >= 'A' && cp <= 'Z') drawGlyph(out.rgba, cell, kUpper[cp - 'A'], 0);
        else if (cp >= 'a' && cp <= 'z') drawGlyph(out.rgba, cell, kLower[cp - 'a'], 0);
        else if (cp >= '0' && cp <= '9') drawGlyph(out.rgba, cell, kDigit[cp - '0'], 0);
        else if (cp != ' ') {
            const char* const* rows = punctRows(char(cp));
            if (rows) drawGlyph(out.rgba, cell, rows, 0);
        }
    }
    for (int i = 0; i < kAccentCount; ++i) {
        const AccentDef& a = kAccents[i];
        int cell = ACCENT_CELL_BASE + i;
        if (a.cp == 0x0153 || a.cp == 0x0152) {
            drawGlyph(out.rgba, cell, kOeRows, 0);
            // petite barre supérieure pour distinguer la ligature
            setCellPixel(out.rgba, cell, 2, 1, 255); setCellPixel(out.rgba, cell, 4, 1, 255);
            continue;
        }
        const char* const* rows = a.upper ? kUpper[a.base - 'a'] : kLower[a.base - 'a'];
        int shift = (a.upper && a.mark != 5) ? 2 : 0;
        drawGlyph(out.rgba, cell, rows, shift);
        drawMark(out.rgba, cell, a.mark, a.upper ? shift : 0);
    }
    for (const auto& sp : kSpecials) drawSpecial(out.rgba, SPECIAL_CELL_BASE + sp.slot, sp.slot);
}

} // namespace aetheria

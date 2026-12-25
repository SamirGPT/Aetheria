#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "textures.hpp"

namespace aetheria {

constexpr int FONT_CELL_W = 8;
constexpr int FONT_CELL_H = 10;
constexpr int FONT_COLS = 16;
constexpr int FONT_ROWS = 12;
constexpr int FONT_CELLS = FONT_COLS * FONT_ROWS; // 192
constexpr float FONT_ADVANCE = 6.0f;   // en pixels de base (cellule 8x10)
constexpr float FONT_SPACE = 4.0f;
constexpr float FONT_LINE_H = 11.0f;

// Rastérise la police maison (traits vectoriels 4x6 → bitmap 8x10) dans un atlas 128x120.
void buildFontAtlas(TextureData& out);
// Convertit un point de code Unicode en cellule de l'atlas (0..191).
int fontGlyphIndex(uint32_t codepoint);

} // namespace aetheria

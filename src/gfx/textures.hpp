#pragma once
#include <cstdint>
#include <vector>

namespace aetheria {

struct TextureData {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    void resize(int w_, int h_) { w = w_; h = h_; rgba.assign(size_t(w) * h * 4, 0); }
};

constexpr int ATLAS_SIZE = 256;
constexpr int TILE_PX = 32;
constexpr int ATLAS_COLS = 8;

void buildTerrainAtlas(TextureData& out);
void buildItemAtlas(TextureData& out);

} // namespace aetheria

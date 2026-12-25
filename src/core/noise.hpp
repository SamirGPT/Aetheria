#pragma once
#include <cstdint>
#include <array>

namespace aetheria {

class Noise {
public:
    explicit Noise(uint32_t seed = 1337);
    void reseed(uint32_t seed);
    float noise2(float x, float y) const;
    float noise3(float x, float y, float z) const;
    float fbm2(float x, float y, int octaves, float lacunarity = 2.0f, float gain = 0.5f) const;
    float fbm3(float x, float y, float z, int octaves, float lacunarity = 2.0f, float gain = 0.5f) const;
    float ridged2(float x, float y, int octaves) const;
private:
    std::array<uint8_t, 512> perm_{};
    static float fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
    static float grad2(int h, float x, float y);
    static float grad3(int h, float x, float y, float z);
};

} // namespace aetheria

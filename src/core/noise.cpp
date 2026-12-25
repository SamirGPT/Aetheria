#include "noise.hpp"
#include <cmath>
#include <numeric>
#include <array>

namespace aetheria {

Noise::Noise(uint32_t seed) { reseed(seed); }

void Noise::reseed(uint32_t seed) {
    std::array<uint8_t, 256> p{};
    std::iota(p.begin(), p.end(), 0);
    uint32_t s = seed * 2654435761u + 0x9E3779B9u;
    for (int i = 255; i > 0; --i) {
        s = s * 1664525u + 1013904223u;
        int j = int(s >> 8) % (i + 1);
        std::swap(p[i], p[j]);
    }
    for (int i = 0; i < 512; ++i) perm_[i] = p[i & 255];
}

float Noise::grad2(int h, float x, float y) {
    switch (h & 7) {
        case 0: return x + y; case 1: return -x + y; case 2: return x - y; case 3: return -x - y;
        case 4: return x * 1.4142f; case 5: return -x * 1.4142f; case 6: return y * 1.4142f; default: return -y * 1.4142f;
    }
}
float Noise::grad3(int h, float x, float y, float z) {
    switch (h & 15) {
        case 0: return x + y; case 1: return -x + y; case 2: return x - y; case 3: return -x - y;
        case 4: return x + z; case 5: return -x + z; case 6: return x - z; case 7: return -x - z;
        case 8: return y + z; case 9: return -y + z; case 10: return y - z; case 11: return -y - z;
        case 12: return x + y; case 13: return -x + y; case 14: return -y + z; default: return -y - z;
    }
}

float Noise::noise2(float x, float y) const {
    int xi = int(std::floor(x)), yi = int(std::floor(y));
    float xf = x - float(xi), yf = y - float(yi);
    int X = xi & 255, Y = yi & 255;
    float u = fade(xf), v = fade(yf);
    int aa = perm_[perm_[X] + Y], ab = perm_[perm_[X] + Y + 1];
    int ba = perm_[perm_[X + 1] + Y], bb = perm_[perm_[X + 1] + Y + 1];
    float x1 = grad2(aa, xf, yf) + u * (grad2(ba, xf - 1, yf) - grad2(aa, xf, yf));
    float x2 = grad2(ab, xf, yf - 1) + u * (grad2(bb, xf - 1, yf - 1) - grad2(ab, xf, yf - 1));
    return (x1 + v * (x2 - x1)) * 0.7071f;
}

float Noise::noise3(float x, float y, float z) const {
    int xi = int(std::floor(x)), yi = int(std::floor(y)), zi = int(std::floor(z));
    float xf = x - float(xi), yf = y - float(yi), zf = z - float(zi);
    int X = xi & 255, Y = yi & 255, Z = zi & 255;
    float u = fade(xf), v = fade(yf), w = fade(zf);
    int A = perm_[X] + Y, AA = perm_[A] + Z, AB = perm_[A + 1] + Z;
    int B = perm_[X + 1] + Y, BA = perm_[B] + Z, BB = perm_[B + 1] + Z;
    float l000 = grad3(perm_[AA], xf, yf, zf), l100 = grad3(perm_[BA], xf - 1, yf, zf);
    float l010 = grad3(perm_[AB], xf, yf - 1, zf), l110 = grad3(perm_[BB], xf - 1, yf - 1, zf);
    float l001 = grad3(perm_[AA + 1], xf, yf, zf - 1), l101 = grad3(perm_[BA + 1], xf - 1, yf, zf - 1);
    float l011 = grad3(perm_[AB + 1], xf, yf - 1, zf - 1), l111 = grad3(perm_[BB + 1], xf - 1, yf - 1, zf - 1);
    float x00 = l000 + u * (l100 - l000), x10 = l010 + u * (l110 - l010);
    float x01 = l001 + u * (l101 - l001), x11 = l011 + u * (l111 - l011);
    float y0 = x00 + v * (x10 - x00), y1 = x01 + v * (x11 - x01);
    return (y0 + w * (y1 - y0)) * 0.94f;
}

float Noise::fbm2(float x, float y, int octaves, float lacunarity, float gain) const {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < octaves; ++i) {
        sum += noise2(x, y) * amp; norm += amp;
        x *= lacunarity; y *= lacunarity; amp *= gain;
    }
    return sum / norm;
}
float Noise::fbm3(float x, float y, float z, int octaves, float lacunarity, float gain) const {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < octaves; ++i) {
        sum += noise3(x, y, z) * amp; norm += amp;
        x *= lacunarity; y *= lacunarity; z *= lacunarity; amp *= gain;
    }
    return sum / norm;
}
float Noise::ridged2(float x, float y, int octaves) const {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < octaves; ++i) {
        float n = 1.0f - std::fabs(noise2(x, y));
        sum += n * n * amp; norm += amp;
        x *= 2.03f; y *= 2.03f; amp *= 0.5f;
    }
    return sum / norm;
}

} // namespace aetheria

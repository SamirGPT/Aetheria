#include "mesher.hpp"
#include <cmath>
#include <cstring>

namespace aetheria {
namespace {

struct MeshView {
    Chunk* nb[3][3]{};
    int ccx = 0, ccz = 0;

    void init(World& w, Chunk& c) {
        ccx = c.cx; ccz = c.cz;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                nb[dz + 1][dx + 1] = w.getChunk(c.cx + dx, c.cz + dz);
    }
    inline uint8_t block(int x, int y, int z) const {
        if (y < 0) return BLOCK_BEDROCK;
        if (y >= WORLD_H) return BLOCK_AIR;
        int cx = floorDiv(x, CHUNK_W), cz = floorDiv(z, CHUNK_W);
        int dx = cx - ccx + 1, dz = cz - ccz + 1;
        if (dx < 0 || dx > 2 || dz < 0 || dz > 2) return BLOCK_AIR;
        Chunk* c = nb[dz][dx];
        if (!c) return BLOCK_AIR;
        return c->blocks[c->idx(x - cx * CHUNK_W, y, z - cz * CHUNK_W)];
    }
    inline uint8_t sky(int x, int y, int z) const {
        if (y < 0) return 0;
        if (y >= WORLD_H) return 15;
        int cx = floorDiv(x, CHUNK_W), cz = floorDiv(z, CHUNK_W);
        int dx = cx - ccx + 1, dz = cz - ccz + 1;
        if (dx < 0 || dx > 2 || dz < 0 || dz > 2) return 15;
        Chunk* c = nb[dz][dx];
        if (!c) return 15;
        return c->sky[c->idx(x - cx * CHUNK_W, y, z - cz * CHUNK_W)];
    }
    inline uint8_t blk(int x, int y, int z) const {
        if (y < 0 || y >= WORLD_H) return 0;
        int cx = floorDiv(x, CHUNK_W), cz = floorDiv(z, CHUNK_W);
        int dx = cx - ccx + 1, dz = cz - ccz + 1;
        if (dx < 0 || dx > 2 || dz < 0 || dz > 2) return 0;
        Chunk* c = nb[dz][dx];
        if (!c) return 0;
        return c->blk[c->idx(x - cx * CHUNK_W, y, z - cz * CHUNK_W)];
    }
    inline bool opaque(int x, int y, int z) const { return blockDef(block(x, y, z)).opaque; }
};

struct FaceDef {
    int8_t nx, ny, nz;
    float shade;
    float corner[4][3];
};

// Les 4 coins de chaque face sont donnés dans le sens trigonométrique vu de l'extérieur.
static const FaceDef kFaces[6] = {
    { 1, 0, 0, 0.82f, {{1,0,1},{1,0,0},{1,1,0},{1,1,1}}},
    {-1, 0, 0, 0.75f, {{0,0,0},{0,0,1},{0,1,1},{0,1,0}}},
    { 0, 1, 0, 1.00f, {{0,1,0},{0,1,1},{1,1,1},{1,1,0}}},
    { 0,-1, 0, 0.55f, {{0,0,1},{0,0,0},{1,0,0},{1,0,1}}},
    { 0, 0, 1, 0.88f, {{0,0,1},{1,0,1},{1,1,1},{0,1,1}}},
    { 0, 0,-1, 0.70f, {{1,0,0},{0,0,0},{0,1,0},{1,1,0}}},
};
// UV par coins (pour les faces latérales): v0 en haut de la tuile.
static const float kFaceUV[6][4][2] = {
    {{0,1},{1,1},{1,0},{0,0}}, // +X
    {{0,1},{1,1},{1,0},{0,0}}, // -X
    {{0,1},{0,0},{1,0},{1,1}}, // +Y
    {{0,1},{0,0},{1,0},{1,1}}, // -Y
    {{0,1},{1,1},{1,0},{0,0}}, // +Z
    {{0,1},{1,1},{1,0},{0,0}}, // -Z
};

inline void tileUV(uint8_t tile, float& u0, float& v0, float& u1, float& v1) {
    int col = tile & 7, row = (tile >> 3) & 7;
    constexpr float inv = 1.0f / 256.0f;
    u0 = (col * 32 + 0.5f) * inv; u1 = ((col + 1) * 32 - 0.5f) * inv;
    v0 = (row * 32 + 0.5f) * inv; v1 = ((row + 1) * 32 - 0.5f) * inv;
}

inline void pushQuad(std::vector<Vertex>& out, const Vertex v[4], bool flip) {
    if (!flip) {
        out.push_back(v[0]); out.push_back(v[1]); out.push_back(v[2]);
        out.push_back(v[0]); out.push_back(v[2]); out.push_back(v[3]);
    } else {
        out.push_back(v[0]); out.push_back(v[1]); out.push_back(v[3]);
        out.push_back(v[1]); out.push_back(v[2]); out.push_back(v[3]);
    }
}

inline bool shouldDrawFace(uint8_t self, uint8_t other, bool selfWater) {
    if (selfWater) {
        if (other == BLOCK_WATER || blockOpaque(other)) return false;
        return true;
    }
    if (blockOpaque(other)) return false;
    if (other == self && self == BLOCK_LEAVES) return false;
    return true;
}

} // namespace

void rebuildChunkMesh(World& world, Chunk& chunk) {
    MeshView view; view.init(world, chunk);
    chunk.solidMesh.clear(); chunk.waterMesh.clear();
    chunk.solidMesh.reserve(16384); chunk.waterMesh.reserve(2048);

    const int baseX = chunk.cx * CHUNK_W, baseZ = chunk.cz * CHUNK_W;
    auto smoothLight = [&](int fx, int fy, int fz, int t1x, int t1y, int t1z, int t2x, int t2y, int t2z, float& outSky, float& outBlk) {
        const int dx[4] = {0, t1x, t2x, t1x + t2x};
        const int dy[4] = {0, t1y, t2y, t1y + t2y};
        const int dz[4] = {0, t1z, t2z, t1z + t2z};
        int skySum = 0, blkSum = 0, cnt = 0;
        for (int k = 0; k < 4; ++k) {
            int x = fx + dx[k], y = fy + dy[k], z = fz + dz[k];
            if (y < 0 || y >= WORLD_H) continue;
            if (view.opaque(x, y, z)) continue;
            skySum += view.sky(x, y, z); blkSum += view.blk(x, y, z); ++cnt;
        }
        if (cnt == 0) { outSky = 0; outBlk = 0; }
        else { outSky = float(skySum) / float(cnt * 15); outBlk = float(blkSum) / float(cnt * 15); }
    };

    for (int y = 0; y < WORLD_H; ++y) {
        for (int z = 0; z < CHUNK_W; ++z) {
            for (int x = 0; x < CHUNK_W; ++x) {
                uint8_t id = chunk.blocks[chunk.idx(x, y, z)];
                if (id == BLOCK_AIR) continue;
                const BlockDef& def = blockDef(id);
                int wx = baseX + x, wz = baseZ + z;

                if (def.plant) {
                    float u0, v0, u1, v1; tileUV(def.side, u0, v0, u1, v1);
                    float sky = view.sky(wx, y, wz) / 15.0f;
                    float blk = view.blk(wx, y, wz) / 15.0f;
                    float shade = 0.92f;
                    if (y > 0 && blockOpaque(view.block(wx, y - 1, wz))) { shade = 1.0f; }
                    // Deux plans croisés, chacun dans les deux sens (pas de face arrière visible).
                    const float ax = 0.08f, bx = 0.92f;
                    struct Cross { float x0, z0, x1, z1; };
                    Cross crosses[2] = {{ax, ax, bx, bx}, {bx, ax, ax, bx}};
                    for (const auto& cr : crosses) {
                        for (int side = 0; side < 2; ++side) {
                            Vertex q[4];
                            auto setv = [&](int i, float px, float py, float pz, float uu, float vv) {
                                q[i] = {px, py, pz, uu, vv, shade, sky, blk};
                            };
                            if (side == 0) {
                                setv(0, wx + cr.x0, float(y), wz + cr.z0, u0, v1);
                                setv(1, wx + cr.x1, float(y), wz + cr.z1, u1, v1);
                                setv(2, wx + cr.x1, float(y + 1), wz + cr.z1, u1, v0);
                                setv(3, wx + cr.x0, float(y + 1), wz + cr.z0, u0, v0);
                            } else {
                                setv(0, wx + cr.x1, float(y), wz + cr.z1, u1, v1);
                                setv(1, wx + cr.x0, float(y), wz + cr.z0, u0, v1);
                                setv(2, wx + cr.x0, float(y + 1), wz + cr.z0, u0, v0);
                                setv(3, wx + cr.x1, float(y + 1), wz + cr.z1, u1, v0);
                            }
                            pushQuad(chunk.solidMesh, q, false);
                        }
                    }
                    continue;
                }

                bool isWater = (id == BLOCK_WATER);
                for (int f = 0; f < 6; ++f) {
                    const FaceDef& fd = kFaces[f];
                    int fx = wx + fd.nx, fy = y + fd.ny, fz = wz + fd.nz;
                    uint8_t other = view.block(fx, fy, fz);
                    if (!shouldDrawFace(id, other, isWater)) continue;
                    uint8_t tile = (fd.ny > 0) ? def.top : (fd.ny < 0 ? def.bottom : def.side);
                    float u0, v0, u1, v1; tileUV(tile, u0, v0, u1, v1);
                    Vertex q[4]; int ao[4];
                    for (int i = 0; i < 4; ++i) {
                        const float* cpos = fd.corner[i];
                        // directions tangentes pour l'occlusion ambiante
                        int t1[3] = {0, 0, 0}, t2[3] = {0, 0, 0};
                        int axes[2];
                        if (fd.nx != 0) { axes[0] = 1; axes[1] = 2; }
                        else if (fd.ny != 0) { axes[0] = 0; axes[1] = 2; }
                        else { axes[0] = 0; axes[1] = 1; }
                        for (int k = 0; k < 2; ++k) {
                            int a = axes[k];
                            int sign = cpos[a] > 0.5f ? 1 : -1;
                            if (k == 0) t1[a] = sign; else t2[a] = sign;
                        }
                        bool s1 = view.opaque(fx + t1[0], fy + t1[1], fz + t1[2]);
                        bool s2 = view.opaque(fx + t2[0], fy + t2[1], fz + t2[2]);
                        bool cr = view.opaque(fx + t1[0] + t2[0], fy + t1[1] + t2[1], fz + t1[2] + t2[2]);
                        int level = (s1 && s2) ? 0 : 3 - (int(s1) + int(s2) + int(cr));
                        ao[i] = level;
                        float aoShade = (level == 0 ? 0.48f : (level == 1 ? 0.65f : (level == 2 ? 0.83f : 1.0f)));
                        float sky, blk;
                        smoothLight(fx, fy, fz, t1[0], t1[1], t1[2], t2[0], t2[1], t2[2], sky, blk);
                        const float* uv = kFaceUV[f][i];
                        q[i].x = wx + cpos[0]; q[i].y = y + cpos[1]; q[i].z = wz + cpos[2];
                        q[i].u = uv[0] == 0.0f ? u0 : u1;
                        q[i].v = uv[1] == 0.0f ? v0 : v1;
                        q[i].shade = fd.shade * aoShade;
                        q[i].sky = sky; q[i].blk = blk;
                    }
                    bool flip = (ao[0] + ao[2]) < (ao[1] + ao[3]);
                    pushQuad(isWater ? chunk.waterMesh : chunk.solidMesh, q, flip);
                }
            }
        }
    }
    chunk.meshBuilt = true;
    chunk.meshDirty = false;
    ++chunk.meshRevision;
}

} // namespace aetheria

#include "world.hpp"
#include "mesher.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace aetheria {

static const int kDir6[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
static double nowMs() {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

World::World(uint32_t seed) : seed_(seed), noise_(seed) {}

void World::reset(uint32_t seed) {
    clearWorldData();
    seed_ = seed;
    noise_.reseed(seed);
    totalGenerated_ = 0;
}

void World::clearWorldData() {
    chunks_.clear();
    colCache_.clear();
    edits_.clear();
    beacons_.clear();
    skyRemoveQ_.clear(); skyAddQ_.clear(); blkRemoveQ_.clear(); blkAddQ_.clear();
    pendingSkyAdds_.clear();
    genQueue_.clear(); genCursor_ = 0;
    streamingInit_ = false;
    loadingProgress_ = 0.0f;
    desiredTotal_ = 0;
}

Chunk* World::getChunk(int cx, int cz) {
    auto it = chunks_.find(chunkKey(cx, cz));
    return it == chunks_.end() ? nullptr : it->second.get();
}
const Chunk* World::getChunk(int cx, int cz) const {
    auto it = chunks_.find(chunkKey(cx, cz));
    return it == chunks_.end() ? nullptr : it->second.get();
}
bool World::isChunkGenerated(int cx, int cz) const {
    const Chunk* c = getChunk(cx, cz);
    return c && c->generated;
}
bool World::isBlockLoaded(int x, int z) const {
    return isChunkGenerated(floorDiv(x, CHUNK_W), floorDiv(z, CHUNK_W));
}

uint8_t World::getBlock(int x, int y, int z) const {
    if (y < 0) return BLOCK_BEDROCK;
    if (y >= WORLD_H) return BLOCK_AIR;
    const Chunk* c = getChunk(floorDiv(x, CHUNK_W), floorDiv(z, CHUNK_W));
    if (!c || !c->generated) return BLOCK_AIR;
    return c->blocks[c->idx(modPos(x, CHUNK_W), y, modPos(z, CHUNK_W))];
}
uint8_t World::getSky(int x, int y, int z) const {
    if (y < 0) return 0;
    if (y >= WORLD_H) return 15;
    const Chunk* c = getChunk(floorDiv(x, CHUNK_W), floorDiv(z, CHUNK_W));
    if (!c || !c->generated) return 15;
    return c->sky[c->idx(modPos(x, CHUNK_W), y, modPos(z, CHUNK_W))];
}
uint8_t World::getBlk(int x, int y, int z) const {
    if (y < 0 || y >= WORLD_H) return 0;
    const Chunk* c = getChunk(floorDiv(x, CHUNK_W), floorDiv(z, CHUNK_W));
    if (!c || !c->generated) return 0;
    return c->blk[c->idx(modPos(x, CHUNK_W), y, modPos(z, CHUNK_W))];
}
bool World::columnSheltered(int x, int z, int y) const {
    for (int yy = std::max(y + 1, 0); yy < WORLD_H; ++yy) {
        if (blockDef(getBlock(x, yy, z)).opacity > 0) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Lighting
// ---------------------------------------------------------------------------
void World::markMeshDirtyAt(int x, int z) {
    Chunk* c = getChunk(floorDiv(x, CHUNK_W), floorDiv(z, CHUNK_W));
    if (c && c->generated) c->meshDirty = true;
}
void World::markBlockCellDirty(int x, int y, int z) {
    (void)y;
    markMeshDirtyAt(x, z);
    int cx = floorDiv(x, CHUNK_W), cz = floorDiv(z, CHUNK_W);
    int lx = modPos(x, CHUNK_W), lz = modPos(z, CHUNK_W);
    for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) {
        if (dx == 0 && dz == 0) continue;
        bool on = (dx == 0 || (dx < 0 ? lx == 0 : lx == CHUNK_W - 1)) &&
                  (dz == 0 || (dz < 0 ? lz == 0 : lz == CHUNK_W - 1));
        if (on) {
            Chunk* c = getChunk(cx + dx, cz + dz);
            if (c && c->generated) c->meshDirty = true;
        }
    }
}
void World::markLightCellDirty(int x, int y, int z) { markBlockCellDirty(x, y, z); }

void World::drainSkyRemove(int* steps) {
    while (!skyRemoveQ_.empty() && (!steps || *steps > 0)) {
        LightNode n = skyRemoveQ_.front(); skyRemoveQ_.pop_front();
        if (steps) --(*steps);
        if (n.y < 0 || n.y >= WORLD_H) continue;
        for (int d = 0; d < 6; ++d) {
            int nx = n.x + kDir6[d][0], ny = n.y + kDir6[d][1], nz = n.z + kDir6[d][2];
            if (ny < 0 || ny >= WORLD_H) continue;
            Chunk* tc = getChunk(floorDiv(nx, CHUNK_W), floorDiv(nz, CHUNK_W));
            if (!tc || !tc->generated) continue;
            int ti = tc->idx(modPos(nx, CHUNK_W), ny, modPos(nz, CHUNK_W));
            uint8_t nl = tc->sky[ti];
            if (nl == 0) continue;
            if (nl < n.level) {
                tc->sky[ti] = 0;
                markLightCellDirty(nx, ny, nz);
                skyRemoveQ_.push_back({nx, int16_t(ny), nz, nl});
            } else {
                skyAddQ_.push_back({nx, int16_t(ny), nz, nl});
            }
        }
    }
}
void World::drainSkyAdd(int* steps) {
    while (!skyAddQ_.empty() && (!steps || *steps > 0)) {
        LightNode n = skyAddQ_.front(); skyAddQ_.pop_front();
        if (steps) --(*steps);
        if (n.y < 0 || n.y >= WORLD_H) continue;
        Chunk* c = getChunk(floorDiv(n.x, CHUNK_W), floorDiv(n.z, CHUNK_W));
        if (!c || !c->generated) continue;
        int ci = c->idx(modPos(n.x, CHUNK_W), n.y, modPos(n.z, CHUNK_W));
        int lvl = c->sky[ci];
        if (lvl <= 1) continue;
        for (int d = 0; d < 6; ++d) {
            int nx = n.x + kDir6[d][0], ny = n.y + kDir6[d][1], nz = n.z + kDir6[d][2];
            if (ny < 0 || ny >= WORLD_H) continue;
            Chunk* tc = getChunk(floorDiv(nx, CHUNK_W), floorDiv(nz, CHUNK_W));
            if (!tc || !tc->generated) continue;
            int ti = tc->idx(modPos(nx, CHUNK_W), ny, modPos(nz, CHUNK_W));
            if (blockDef(tc->blocks[ti]).opaque) continue;
            int nlvl = lvl - 1;
            if (nlvl > tc->sky[ti]) {
                tc->sky[ti] = uint8_t(nlvl);
                markLightCellDirty(nx, ny, nz);
                skyAddQ_.push_back({nx, int16_t(ny), nz, uint8_t(nlvl)});
            }
        }
    }
}
void World::drainBlkRemove(int* steps) {
    while (!blkRemoveQ_.empty() && (!steps || *steps > 0)) {
        LightNode n = blkRemoveQ_.front(); blkRemoveQ_.pop_front();
        if (steps) --(*steps);
        if (n.y < 0 || n.y >= WORLD_H) continue;
        for (int d = 0; d < 6; ++d) {
            int nx = n.x + kDir6[d][0], ny = n.y + kDir6[d][1], nz = n.z + kDir6[d][2];
            if (ny < 0 || ny >= WORLD_H) continue;
            Chunk* tc = getChunk(floorDiv(nx, CHUNK_W), floorDiv(nz, CHUNK_W));
            if (!tc || !tc->generated) continue;
            int ti = tc->idx(modPos(nx, CHUNK_W), ny, modPos(nz, CHUNK_W));
            uint8_t nl = tc->blk[ti];
            if (nl == 0) continue;
            if (nl < n.level) {
                tc->blk[ti] = 0;
                markLightCellDirty(nx, ny, nz);
                blkRemoveQ_.push_back({nx, int16_t(ny), nz, nl});
            } else {
                blkAddQ_.push_back({nx, int16_t(ny), nz, nl});
            }
        }
    }
}
void World::drainBlkAdd(int* steps) {
    while (!blkAddQ_.empty() && (!steps || *steps > 0)) {
        LightNode n = blkAddQ_.front(); blkAddQ_.pop_front();
        if (steps) --(*steps);
        if (n.y < 0 || n.y >= WORLD_H) continue;
        Chunk* c = getChunk(floorDiv(n.x, CHUNK_W), floorDiv(n.z, CHUNK_W));
        if (!c || !c->generated) continue;
        int ci = c->idx(modPos(n.x, CHUNK_W), n.y, modPos(n.z, CHUNK_W));
        int lvl = c->blk[ci];
        if (lvl <= 1) continue;
        for (int d = 0; d < 6; ++d) {
            int nx = n.x + kDir6[d][0], ny = n.y + kDir6[d][1], nz = n.z + kDir6[d][2];
            if (ny < 0 || ny >= WORLD_H) continue;
            Chunk* tc = getChunk(floorDiv(nx, CHUNK_W), floorDiv(nz, CHUNK_W));
            if (!tc || !tc->generated) continue;
            int ti = tc->idx(modPos(nx, CHUNK_W), ny, modPos(nz, CHUNK_W));
            if (blockDef(tc->blocks[ti]).opaque) continue;
            int nlvl = lvl - 1;
            if (nlvl > tc->blk[ti]) {
                tc->blk[ti] = uint8_t(nlvl);
                markLightCellDirty(nx, ny, nz);
                blkAddQ_.push_back({nx, int16_t(ny), nz, uint8_t(nlvl)});
            }
        }
    }
}

void World::removeBlkLightAt(int x, int y, int z) {
    if (y < 0 || y >= WORLD_H) return;
    Chunk* c = getChunk(floorDiv(x, CHUNK_W), floorDiv(z, CHUNK_W));
    if (!c || !c->generated) return;
    int i = c->idx(modPos(x, CHUNK_W), y, modPos(z, CHUNK_W));
    uint8_t old = c->blk[i];
    if (old == 0) return;
    c->blk[i] = 0;
    markLightCellDirty(x, y, z);
    blkRemoveQ_.push_back({x, int16_t(y), z, old});
    drainBlkRemove(nullptr); // remplit blkAddQ_ avec les sources voisines
}

void World::recomputeSkyColumn(int x, int z) {
    Chunk* c = getChunk(floorDiv(x, CHUNK_W), floorDiv(z, CHUNK_W));
    if (!c || !c->generated) return;
    int lx = modPos(x, CHUNK_W), lz = modPos(z, CHUNK_W);
    int light = 15;
    for (int y = WORLD_H - 1; y >= 0; --y) {
        int i = c->idx(lx, y, lz);
        light = std::max(0, light - int(blockDef(c->blocks[i]).opacity));
        int newV = light, oldV = c->sky[i];
        if (newV != oldV) {
            if (oldV > 0) {
                c->sky[i] = 0;
                markLightCellDirty(x, y, z);
                skyRemoveQ_.push_back({x, int16_t(y), z, uint8_t(oldV)});
            }
            if (newV > 0) pendingSkyAdds_.push_back({x, int16_t(y), z, uint8_t(newV)});
        }
    }
}

void World::enqueueNeighborSources(int x, int y, int z) {
    for (int d = 0; d < 6; ++d) {
        int nx = x + kDir6[d][0], ny = y + kDir6[d][1], nz = z + kDir6[d][2];
        if (ny < 0 || ny >= WORLD_H) continue;
        uint8_t s = getSky(nx, ny, nz);
        if (s > 1) skyAddQ_.push_back({nx, int16_t(ny), nz, s});
        uint8_t b = getBlk(nx, ny, nz);
        if (b > 1) blkAddQ_.push_back({nx, int16_t(ny), nz, b});
    }
}

void World::flushAllLight() {
    drainSkyRemove(nullptr);
    for (auto& n : pendingSkyAdds_) {
        Chunk* c = getChunk(floorDiv(n.x, CHUNK_W), floorDiv(n.z, CHUNK_W));
        if (!c || !c->generated) continue;
        int i = c->idx(modPos(n.x, CHUNK_W), n.y, modPos(n.z, CHUNK_W));
        if (n.level > c->sky[i]) { c->sky[i] = n.level; markLightCellDirty(n.x, n.y, n.z); skyAddQ_.push_back(n); }
    }
    pendingSkyAdds_.clear();
    drainSkyAdd(nullptr); drainBlkRemove(nullptr); drainBlkAdd(nullptr);
}

bool World::setBlock(int x, int y, int z, uint8_t id, bool record) {
    if (y <= 0 || y >= WORLD_H) return false;
    if (id >= BLOCK_COUNT) return false;
    Chunk* c = getChunk(floorDiv(x, CHUNK_W), floorDiv(z, CHUNK_W));
    if (!c || !c->generated || !c->meshBuilt) { /* autorise aussi les chunks non encore maillés */ }
    if (!c || !c->generated) return false;
    int lx = modPos(x, CHUNK_W), lz = modPos(z, CHUNK_W);
    int i = c->idx(lx, y, lz);
    uint8_t old = c->blocks[i];
    if (old == id) return false;
    BlockPos pos{x, y, z};
    if (record) edits_[packPos(x, y, z)] = id;

    // 1. retire la lumière de bloc présente dans la cellule
    removeBlkLightAt(x, y, z);

    // 2. change le bloc
    c->blocks[i] = id;
    if (id != BLOCK_AIR && y > c->maxY) c->maxY = y;
    markBlockCellDirty(x, y, z);

    // 3. met à jour les balises
    if (old == BLOCK_BEACON && id != BLOCK_BEACON) removeBeaconNode(pos);
    if (id == BLOCK_BEACON && old != BLOCK_BEACON) addBeaconNode(pos);
    if (old == BLOCK_BEACON && id == BLOCK_BEACON) { /* rien */ }

    // 4. lumière du ciel : recalcul de la colonne
    pendingSkyAdds_.clear();
    recomputeSkyColumn(x, z);
    drainSkyRemove(nullptr);
    for (auto& n : pendingSkyAdds_) {
        Chunk* pc = getChunk(floorDiv(n.x, CHUNK_W), floorDiv(n.z, CHUNK_W));
        if (!pc || !pc->generated) continue;
        int pi = pc->idx(modPos(n.x, CHUNK_W), n.y, modPos(n.z, CHUNK_W));
        if (n.level > pc->sky[pi]) { pc->sky[pi] = n.level; markLightCellDirty(n.x, n.y, n.z); skyAddQ_.push_back(n); }
    }
    pendingSkyAdds_.clear();

    // 5. sources voisines + émission du nouveau bloc
    enqueueNeighborSources(x, y, z);
    const BlockDef& nd = blockDef(id);
    if (nd.light > 0 && nd.light > c->blk[i]) {
        c->blk[i] = nd.light;
        markLightCellDirty(x, y, z);
        blkAddQ_.push_back({x, int16_t(y), z, nd.light});
    }
    drainSkyAdd(nullptr);
    drainBlkAdd(nullptr);
    return true;
}

bool World::setBlockNoLight(int x, int y, int z, uint8_t id, bool record) {
    if (y <= 0 || y >= WORLD_H || id >= BLOCK_COUNT) return false;
    Chunk* c = getChunk(floorDiv(x, CHUNK_W), floorDiv(z, CHUNK_W));
    if (!c || !c->generated) return false;
    int i = c->idx(modPos(x, CHUNK_W), y, modPos(z, CHUNK_W));
    c->blocks[i] = id;
    if (id != BLOCK_AIR && y > c->maxY) c->maxY = y;
    if (record) edits_[packPos(x, y, z)] = id;
    c->meshDirty = true;
    return true;
}

// ---------------------------------------------------------------------------
// Initialisation lumineuse d'un chunk
// ---------------------------------------------------------------------------
void World::initChunkLighting(Chunk& c) {
    c.sky.fill(0); c.blk.fill(0);
    c.lit = true;
    // Colonnes de lumière du ciel
    for (int lz = 0; lz < CHUNK_W; ++lz) {
        for (int lx = 0; lx < CHUNK_W; ++lx) {
            int light = 15;
            for (int y = WORLD_H - 1; y >= 0; --y) {
                int i = c.idx(lx, y, lz);
                light = std::max(0, light - int(blockDef(c.blocks[i]).opacity));
                c.sky[i] = uint8_t(light);
            }
        }
    }
    // Cellules frontières : push pour propager vers/depuis les voisins chargés
    auto pushSky = [&](Chunk* cc, int lx, int y, int lz, int wx, int wz) {
        uint8_t s = cc->sky[cc->idx(lx, y, lz)];
        if (s > 1) skyAddQ_.push_back({wx, int16_t(y), wz, s});
    };
    auto pushBlk = [&](Chunk* cc, int lx, int y, int lz, int wx, int wz) {
        uint8_t b = cc->blk[cc->idx(lx, y, lz)];
        if (b > 1) blkAddQ_.push_back({wx, int16_t(y), wz, b});
    };
    int bx = c.cx * CHUNK_W, bz = c.cz * CHUNK_W;
    for (int y = 0; y < WORLD_H; ++y) {
        for (int t = 0; t < CHUNK_W; ++t) {
            pushSky(&c, 0, y, t, bx, bz + t); pushSky(&c, 15, y, t, bx + 15, bz + t);
            pushSky(&c, t, y, 0, bx + t, bz); pushSky(&c, t, y, 15, bx + t, bz + 15);
            pushBlk(&c, 0, y, t, bx, bz + t); pushBlk(&c, 15, y, t, bx + 15, bz + t);
            pushBlk(&c, t, y, 0, bx + t, bz); pushBlk(&c, t, y, 15, bx + t, bz + 15);
        }
        // voisins chargés : leurs cellules frontalières éclairent le nouveau chunk
        Chunk* l = getChunk(c.cx - 1, c.cz); if (l && l->generated) for (int t = 0; t < 16; ++t) { pushSky(l, 15, y, t, bx - 1, bz + t); pushBlk(l, 15, y, t, bx - 1, bz + t); }
        Chunk* r = getChunk(c.cx + 1, c.cz); if (r && r->generated) for (int t = 0; t < 16; ++t) { pushSky(r, 0, y, t, bx + 16, bz + t); pushBlk(r, 0, y, t, bx + 16, bz + t); }
        Chunk* f = getChunk(c.cx, c.cz - 1); if (f && f->generated) for (int t = 0; t < 16; ++t) { pushSky(f, t, y, 15, bx + t, bz - 1); pushBlk(f, t, y, 15, bx + t, bz - 1); }
        Chunk* b = getChunk(c.cx, c.cz + 1); if (b && b->generated) for (int t = 0; t < 16; ++t) { pushSky(b, t, y, 0, bx + t, bz + 16); pushBlk(b, t, y, 0, bx + t, bz + 16); }
    }
    // Propagation interne du ciel + émetteurs
    for (int y = 0; y < WORLD_H; ++y) {
        for (int lz = 0; lz < CHUNK_W; ++lz) {
            for (int lx = 0; lx < CHUNK_W; ++lx) {
                int i = c.idx(lx, y, lz);
                uint8_t id = c.blocks[i];
                const BlockDef& d = blockDef(id);
                if (d.light > 0) {
                    c.blk[i] = d.light;
                    blkAddQ_.push_back({bx + lx, int16_t(y), bz + lz, d.light});
                }
                uint8_t s = c.sky[i];
                if (s > 1 && !blockDef(id).opaque) {
                    bool border = (lx == 0 || lx == 15 || lz == 0 || lz == 15);
                    if (!border) {
                        bool need = false;
                        for (int dd = 0; dd < 6 && !need; ++dd) {
                            int nx = lx + kDir6[dd][0], ny = y + kDir6[dd][1], nz = lz + kDir6[dd][2];
                            if (nx < 0 || nx >= CHUNK_W || nz < 0 || nz >= CHUNK_W || ny < 0 || ny >= WORLD_H) continue;
                            int ni = c.idx(nx, ny, nz);
                            if (blockDef(c.blocks[ni]).opaque) continue;
                            if (c.sky[ni] < s - 1) need = true;
                        }
                        if (need) skyAddQ_.push_back({bx + lx, int16_t(y), bz + lz, s});
                    }
                }
            }
        }
    }
    // Les voisins déjà maillés devront être reconstruits (frontières, lumière)
    for (int dz = -1; dz <= 1; ++dz) for (int dx = -1; dx <= 1; ++dx) {
        if (dx == 0 && dz == 0) continue;
        Chunk* nc = getChunk(c.cx + dx, c.cz + dz);
        if (nc && nc->generated) nc->meshDirty = true;
    }
}

void World::applySavedEditsToChunk(Chunk& c) {
    int bx = c.cx * CHUNK_W, bz = c.cz * CHUNK_W;
    for (const auto& [key, block] : edits_) {
        int x = unpackX(key), z = unpackZ(key), y = unpackY(key);
        if (x < bx || x >= bx + CHUNK_W || z < bz || z >= bz + CHUNK_W) continue;
        if (y <= 0 || y >= WORLD_H) continue;
        c.blocks[c.idx(x - bx, y, z - bz)] = block;
    }
}

// ---------------------------------------------------------------------------
// Streaming
// ---------------------------------------------------------------------------
void World::rebuildStreamQueues() {
    int loadR = renderDist_ + 1;
    genQueue_.clear();
    for (int dz = -loadR; dz <= loadR; ++dz) {
        for (int dx = -loadR; dx <= loadR; ++dx) {
            int cx = centerCx_ + dx, cz = centerCz_ + dz;
            if (!isChunkGenerated(cx, cz)) genQueue_.push_back({cx, cz});
        }
    }
    std::sort(genQueue_.begin(), genQueue_.end(), [&](const auto& a, const auto& b) {
        long da = long(a.first - centerCx_) * (a.first - centerCx_) + long(a.second - centerCz_) * (a.second - centerCz_);
        long db = long(b.first - centerCx_) * (b.first - centerCx_) + long(b.second - centerCz_) * (b.second - centerCz_);
        if (da != db) return da < db;
        if (a.second != b.second) return a.second < b.second;
        return a.first < b.first;
    });
    genCursor_ = 0;
    desiredTotal_ = (2 * loadR + 1) * (2 * loadR + 1);
    // décharge les chunks trop éloignés (marge de 1 au-delà de la zone de génération)
    int keepR = loadR + 1;
    for (auto it = chunks_.begin(); it != chunks_.end();) {
        int cx = chunkKeyX(it->first), cz = chunkKeyZ(it->first);
        if (std::abs(cx - centerCx_) > keepR || std::abs(cz - centerCz_) > keepR) it = chunks_.erase(it);
        else ++it;
    }
}

void World::processLightQueues(int maxSteps) {
    int s = maxSteps;
    drainSkyRemove(&s);
    if (pendingSkyAdds_.empty()) {
        drainSkyAdd(&s); drainBlkRemove(&s); drainBlkAdd(&s);
    }
}

void World::forceGenerate(int cx, int cz) {
    if (isChunkGenerated(cx, cz)) return;
    auto c = std::make_unique<Chunk>();
    c->cx = cx; c->cz = cz;
    generateChunk(*c);
    applySavedEditsToChunk(*c);
    c->generated = true;
    Chunk* raw = c.get();
    chunks_[chunkKey(cx, cz)] = std::move(c);
    initChunkLighting(*raw);
    flushAllLight();
    totalGenerated_++;
}

void World::update(int centerCx, int centerCz, int renderDistance, float budgetMs) {
    double t0 = nowMs();
    renderDistance = std::clamp(renderDistance, 2, MAX_DETAIL_DIST);
    if (!streamingInit_ || centerCx != centerCx_ || centerCz != centerCz_ || renderDistance != renderDist_) {
        centerCx_ = centerCx; centerCz_ = centerCz; renderDist_ = renderDistance;
        rebuildStreamQueues();
        streamingInit_ = true;
    }
    // 1. génération (max 3 chunks / frame, dans le budget)
    int generatedNow = 0;
    while (genCursor_ < genQueue_.size() && generatedNow < 3) {
        auto [cx, cz] = genQueue_[genCursor_++];
        if (isChunkGenerated(cx, cz)) continue;
        auto c = std::make_unique<Chunk>();
        c->cx = cx; c->cz = cz;
        generateChunk(*c);
        applySavedEditsToChunk(*c);
        c->generated = true; c->meshDirty = true; c->meshBuilt = false;
        Chunk* raw = c.get();
        chunks_[chunkKey(cx, cz)] = std::move(c);
        initChunkLighting(*raw);
        totalGenerated_++;
        generatedNow++;
        if (nowMs() - t0 > budgetMs && generatedNow >= 1) break;
    }

    // 2. lumière
    if (genCursor_ >= genQueue_.size()) processLightQueues(180000);
    else processLightQueues(3000);

    // 3. maillage
    if (genCursor_ >= genQueue_.size() && lightQueuesEmpty()) {
        int built = 0;
        while (built < 3) {
            Chunk* best = nullptr; long bestD = 0;
            int meshR = renderDist_;
            for (auto& [key, ptr] : chunks_) {
                Chunk* c = ptr.get();
                if (!c->generated || !c->meshDirty) continue;
                int dx = c->cx - centerCx_, dz = c->cz - centerCz_;
                if (std::abs(dx) > meshR || std::abs(dz) > meshR) continue;
                bool neigh = true;
                for (int oz = -1; oz <= 1 && neigh; ++oz) for (int ox = -1; ox <= 1; ++ox)
                    if (!isChunkGenerated(c->cx + ox, c->cz + oz)) { neigh = false; break; }
                if (!neigh) continue;
                long d = long(dx) * dx + long(dz) * dz;
                if (!best || d < bestD || (d == bestD && key < chunkKey(best->cx, best->cz))) { best = c; bestD = d; }
            }
            if (!best) break;
            rebuildChunkMesh(*this, *best);
            ++built;
            if (nowMs() - t0 > budgetMs && built >= 1) break;
        }
    }

    // 4. progression
    int remaining = int(genQueue_.size() - genCursor_);
    float genFrac = 1.0f - float(remaining) / float(std::max(1, desiredTotal_));
    int visTotal = 0, visBuilt = 0;
    int meshR = renderDist_;
    for (int dz = -meshR; dz <= meshR; ++dz) for (int dx = -meshR; dx <= meshR; ++dx) {
        ++visTotal;
        const Chunk* c = getChunk(centerCx_ + dx, centerCz_ + dz);
        if (c && c->meshBuilt && !c->meshDirty) ++visBuilt;
    }
    loadingProgress_ = clampf(0.55f * genFrac + 0.30f * (float(visBuilt) / float(std::max(1, visTotal))) + 0.15f * (lightQueuesEmpty() ? 1.0f : 0.0f), 0.0f, 1.0f);
}

bool World::spawnChunkReady(int cx, int cz) const {
    const Chunk* c = getChunk(cx, cz);
    if (!c || !c->meshBuilt) return false;
    if (!lightQueuesEmpty()) return false;
    return true;
}

// ---------------------------------------------------------------------------
// Sauvegarde des modifications
// ---------------------------------------------------------------------------
std::vector<EditEntry> World::exportEdits() const {
    std::vector<EditEntry> out; out.reserve(edits_.size());
    for (const auto& [key, block] : edits_) out.push_back({unpackX(key), unpackY(key), unpackZ(key), block});
    return out;
}
void World::importEdits(const std::vector<EditEntry>& edits) {
    for (const auto& e : edits) edits_[packPos(e.x, e.y, e.z)] = e.block;
}

// ---------------------------------------------------------------------------
// Raycast DDA
// ---------------------------------------------------------------------------
RaycastHit World::raycast(Vec3 origin, Vec3 dir, float maxDist) const {
    RaycastHit hit;
    dir = normalize(dir);
    int x = int(std::floor(origin.x)), y = int(std::floor(origin.y)), z = int(std::floor(origin.z));
    int sx = dir.x > 0 ? 1 : (dir.x < 0 ? -1 : 0);
    int sy = dir.y > 0 ? 1 : (dir.y < 0 ? -1 : 0);
    int sz = dir.z > 0 ? 1 : (dir.z < 0 ? -1 : 0);
    auto next = [](float o, int cell, int step, float d) {
        if (step == 0) return 1e30f;
        float boundary = float(step > 0 ? cell + 1 : cell);
        return (boundary - o) / d * (step > 0 ? 1.0f : -1.0f) * (step > 0 ? 1.0f : 1.0f);
    };
    // tMax = distance le long du rayon jusqu'à la prochaine frontière
    float tMaxX = sx == 0 ? 1e30f : ((sx > 0 ? (x + 1 - origin.x) : (origin.x - x)) / std::fabs(dir.x));
    float tMaxY = sy == 0 ? 1e30f : ((sy > 0 ? (y + 1 - origin.y) : (origin.y - y)) / std::fabs(dir.y));
    float tMaxZ = sz == 0 ? 1e30f : ((sz > 0 ? (z + 1 - origin.z) : (origin.z - z)) / std::fabs(dir.z));
    (void)next;
    float tDeltaX = sx == 0 ? 1e30f : 1.0f / std::fabs(dir.x);
    float tDeltaY = sy == 0 ? 1e30f : 1.0f / std::fabs(dir.y);
    float tDeltaZ = sz == 0 ? 1e30f : 1.0f / std::fabs(dir.z);
    float t = 0.0f; int nx = 0, ny = 0, nz = 0;
    for (int i = 0; i < 512; ++i) {
        uint8_t id = getBlock(x, y, z);
        if (blockTargetable(id)) {
            hit.hit = true; hit.block = {x, y, z}; hit.nx = nx; hit.ny = ny; hit.nz = nz; hit.dist = t; hit.blockId = id;
            return hit;
        }
        if (tMaxX < tMaxY && tMaxX < tMaxZ) {
            t = tMaxX; if (t > maxDist) break;
            x += sx; tMaxX += tDeltaX; nx = -sx; ny = 0; nz = 0;
        } else if (tMaxY < tMaxZ) {
            t = tMaxY; if (t > maxDist) break;
            y += sy; tMaxY += tDeltaY; nx = 0; ny = -sy; nz = 0;
        } else {
            t = tMaxZ; if (t > maxDist) break;
            z += sz; tMaxZ += tDeltaZ; nx = 0; ny = 0; nz = -sz;
        }
        if (y < 0 || y >= WORLD_H) break;
    }
    return hit;
}

// ---------------------------------------------------------------------------
// Tissage d'Écho : balises
// ---------------------------------------------------------------------------
const Beacon* World::findBeacon(BlockPos p) const {
    auto it = beacons_.find(packPos(p.x, p.y, p.z));
    return it == beacons_.end() ? nullptr : &it->second;
}
bool World::isBeaconLinked(BlockPos p) const {
    const Beacon* b = findBeacon(p);
    return b && !b->links.empty();
}
void World::addBeaconNode(BlockPos p) {
    uint64_t k = packPos(p.x, p.y, p.z);
    if (beacons_.find(k) == beacons_.end()) beacons_[k] = Beacon{p, {}};
}
void World::removeBeaconNode(BlockPos p) {
    uint64_t k = packPos(p.x, p.y, p.z);
    auto it = beacons_.find(k);
    if (it == beacons_.end()) return;
    for (uint64_t lk : it->second.links) {
        auto jt = beacons_.find(lk);
        if (jt != beacons_.end()) {
            auto& v = jt->second.links;
            v.erase(std::remove(v.begin(), v.end(), k), v.end());
        }
    }
    beacons_.erase(it);
}
void World::clearBeacons() { beacons_.clear(); }
void World::importBeacon(BlockPos pos, const std::vector<BlockPos>& links) {
    uint64_t k = packPos(pos.x, pos.y, pos.z);
    Beacon b; b.pos = pos;
    for (auto& l : links) b.links.push_back(packPos(l.x, l.y, l.z));
    beacons_[k] = std::move(b);
}
size_t World::activeBeaconCount() const {
    size_t n = 0; for (auto& [k, b] : beacons_) if (!b.links.empty()) ++n; return n;
}
static BlockPos posFromKey(uint64_t k) { return {unpackX(k), unpackY(k), unpackZ(k)}; }

bool World::findWeaveTarget(BlockPos a, BlockPos* outB) const {
    uint64_t ka = packPos(a.x, a.y, a.z);
    const Beacon* ba = findBeacon(a);
    if (!ba) return false;
    double best = 1e18; bool found = false;
    for (const auto& [kb, b] : beacons_) {
        if (kb == ka) continue;
        if (b.links.size() >= 2) continue;
        if (std::find(ba->links.begin(), ba->links.end(), kb) != ba->links.end()) continue;
        // la cible doit être dans un chunk chargé (pour que l'Élan fonctionne)
        if (!isChunkGenerated(floorDiv(b.pos.x, CHUNK_W), floorDiv(b.pos.z, CHUNK_W))) continue;
        float dx = float(b.pos.x - a.x), dy = float(b.pos.y - a.y), dz = float(b.pos.z - a.z);
        float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 > 28.0f * 28.0f) continue;
        if (d2 < best) { best = d2; *outB = b.pos; found = true; }
    }
    return found;
}

EchoAction World::echoActionNear(Vec3 feet, BlockPos* outBeacon, BlockPos* outTarget) const {
    Vec3 center{feet.x, feet.y + 0.9f, feet.z};
    const Beacon* nearest = nullptr; float best = 6.0f * 6.0f;
    for (const auto& [k, b] : beacons_) {
        Vec3 bc{b.pos.x + 0.5f, b.pos.y + 0.5f, b.pos.z + 0.5f};
        float d2 = lengthSq(bc - center);
        if (d2 <= best) { best = d2; nearest = &b; }
    }
    if (!nearest) return EchoAction::None;
    BlockPos a = nearest->pos;
    if (outBeacon) *outBeacon = a;
    // Tant que la balise peut encore accepter un lien (0 ou 1) et qu'une cible libre
    // existe à portée, on propose le Tissage ; sinon, si elle est liée, on propose l'Élan.
    if (nearest->links.size() < 2) {
        BlockPos tgt;
        if (findWeaveTarget(a, &tgt)) { if (outTarget) *outTarget = tgt; return EchoAction::WeaveReady; }
    }
    if (!nearest->links.empty()) return EchoAction::SurgeReady;
    return EchoAction::WeaveTooFar;
}

WeaveResult World::tryWeave(Vec3 feet, BlockPos& outA, BlockPos& outB) {
    Vec3 center{feet.x, feet.y + 0.9f, feet.z};
    const Beacon* nearest = nullptr; float best = 6.0f * 6.0f;
    for (const auto& [k, b] : beacons_) {
        Vec3 bc{b.pos.x + 0.5f, b.pos.y + 0.5f, b.pos.z + 0.5f};
        float d2 = lengthSq(bc - center);
        if (d2 <= best) { best = d2; nearest = &b; }
    }
    if (!nearest) return WeaveResult::NoBeacon;
    outA = nearest->pos;
    if (nearest->links.size() >= 2) return WeaveResult::NoTarget;
    BlockPos tgt;
    if (!findWeaveTarget(outA, &tgt)) return WeaveResult::TooFar;
    outB = tgt;
    uint64_t ka = packPos(outA.x, outA.y, outA.z), kb = packPos(tgt.x, tgt.y, tgt.z);
    beacons_[ka].links.push_back(kb);
    beacons_[kb].links.push_back(ka);
    return WeaveResult::Linked;
}

bool World::teleportTarget(BlockPos from, BlockPos& outTo) const {
    uint64_t k0 = packPos(from.x, from.y, from.z);
    if (beacons_.find(k0) == beacons_.end()) return false;
    // composante connexe
    std::vector<uint64_t> comp; std::vector<uint64_t> stack{k0};
    while (!stack.empty()) {
        uint64_t k = stack.back(); stack.pop_back();
        if (std::find(comp.begin(), comp.end(), k) != comp.end()) continue;
        comp.push_back(k);
        auto it = beacons_.find(k);
        if (it != beacons_.end()) for (uint64_t l : it->second.links) if (beacons_.count(l)) stack.push_back(l);
    }
    std::vector<BlockPos> cands;
    for (uint64_t k : comp) {
        if (k == k0) continue;
        BlockPos p = posFromKey(k);
        if (!isChunkGenerated(floorDiv(p.x, CHUNK_W), floorDiv(p.z, CHUNK_W))) continue;
        cands.push_back(p);
    }
    if (cands.empty()) return false;
    std::sort(cands.begin(), cands.end(), [](const BlockPos& a, const BlockPos& b) {
        if (a.x != b.x) return a.x < b.x; if (a.z != b.z) return a.z < b.z; return a.y < b.y;
    });
    outTo = cands[0];
    return true;
}

bool World::isInDome(Vec3 pos, float radius, BlockPos* which) const {
    float r2 = radius * radius;
    for (const auto& [k, b] : beacons_) {
        if (b.links.empty()) continue;
        Vec3 bc{b.pos.x + 0.5f, b.pos.y + 0.5f, b.pos.z + 0.5f};
        if (lengthSq(pos - bc) <= r2) { if (which) *which = b.pos; return true; }
    }
    return false;
}

std::vector<std::pair<BlockPos, BlockPos>> World::beaconLinks() const {
    std::vector<std::pair<BlockPos, BlockPos>> out;
    for (const auto& [k, b] : beacons_) {
        for (uint64_t l : b.links) if (k < l) out.push_back({b.pos, posFromKey(l)});
    }
    return out;
}

Vec3 World::findSpawn() {
    // Choisit un vallon plat (Plaines ou Forêt) offrant une belle vue sur les montagnes
    // environnantes, pour que le joueur découvre les reliefs dès son apparition.
    Vec3 best{}, fallback{};
    bool haveBest = false, haveFallback = false;
    float bestScore = -1e9f;
    for (int ring = 0; ring <= 400; ring += 8) {
        int samples = ring == 0 ? 1 : 16;
        for (int i = 0; i < samples; ++i) {
            float ang = float(i) * (2.0f * PI / float(samples));
            int x = int(std::round(std::cos(ang) * ring));
            int z = int(std::round(std::sin(ang) * ring));
            TerrainColumn col = terrainAt(x, z);
            if ((col.biome != Biome::Plaines && col.biome != Biome::Foret) || col.height <= SEA_LEVEL + 3 || col.height >= 56) continue;
            // Évite de faire apparaître le joueur au-dessus d'une bouche de grotte.
            if (noise_.noise2(x * 0.030f + 311.0f, z * 0.030f - 127.0f) > 0.26f) continue;
            Vec3 pos{x + 0.5f, float(col.height + 1) + 0.02f, z + 0.5f};
            if (!haveFallback) { fallback = pos; haveFallback = true; }
            int hmin = col.height, hmax = col.height;
            const int ox[6] = {4, -4, 0, 0, 3, -3}, oz[6] = {0, 0, 4, -4, 3, -3};
            for (int k = 0; k < 6; ++k) {
                int hh = terrainAt(x + ox[k], z + oz[k]).height;
                hmin = std::min(hmin, hh); hmax = std::max(hmax, hh);
            }
            int rough = hmax - hmin;
            if (rough > 6) continue;
            int peak = col.height;
            for (int k = 0; k < 8; ++k) {
                float a = float(k) * (2.0f * PI / 8.0f) + 0.35f;
                for (int rad : {58, 82, 108}) {
                    peak = std::max(peak, terrainAt(x + int(std::round(std::cos(a) * rad)), z + int(std::round(std::sin(a) * rad))).height);
                }
            }
            float score = float(peak) * 0.85f - float(rough) * 2.2f - float(ring) * 0.035f;
            if (peak >= 66) score += 9.0f;
            if (col.biome == Biome::Foret) score += 1.5f;
            if (!haveBest || score > bestScore) { best = pos; bestScore = score; haveBest = true; }
        }
        if (haveBest && ring >= 120) break; // un bon vallon proche suffit
    }
    if (haveBest) return best;
    if (haveFallback) return fallback;
    int h = terrainAt(0, 0).height;
    return {0.5f, float(std::max(h, SEA_LEVEL) + 1) + 0.02f, 0.5f};
}

int World::findGroundY(int wx, int wz, int fromY) const {
    if (!isBlockLoaded(wx, wz)) return -1;
    for (int y = std::min(fromY, WORLD_H - 3); y >= 1; --y) {
        uint8_t b = getBlock(wx, y, wz);
        if (!blockSolid(b)) continue;
        uint8_t a1 = getBlock(wx, y + 1, wz), a2 = getBlock(wx, y + 2, wz);
        if (blockSolid(a1) || blockDef(a1).liquid || blockSolid(a2) || blockDef(a2).liquid) continue;
        // vérifie que rien de solide au-dessus (plafond bas)
        if (y + 3 < WORLD_H && blockSolid(getBlock(wx, y + 3, wz))) continue;
        return y;
    }
    return -1;
}

} // namespace aetheria

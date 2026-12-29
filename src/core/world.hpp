#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include "math.hpp"
#include "blocks.hpp"
#include "noise.hpp"

namespace aetheria {

struct Vertex {
    float x, y, z;
    float u, v;
    float shade; // éclairage directionnel * occlusion ambiante
    float sky;   // 0..1
    float blk;   // 0..1
    float r, g, b; // teinte procédurale (biome, eau, feuillage)
};

// 12 biomes : les 6 historiques (index 0..5, compatibilité) + 6 nouveaux écosystèmes.
enum class Biome : uint8_t {
    Ocean = 0, Plaines, Foret, Desert, Pics, Braise,
    Taiga, Savane, Marais, Cerisiers, Jungle, Toundra,
    Count
};
const char* biomeName(Biome b);

struct BiomeColors {
    Vec3 grass{1, 1, 1};
    Vec3 foliage{1, 1, 1};
    Vec3 water{1, 1, 1};
    Vec3 fog{1, 1, 1}; // brume locale très légère propre au biome
};
BiomeColors biomeColorsFor(Biome b);

struct TerrainColumn {
    int height = SEA_LEVEL;
    Biome biome = Biome::Plaines;
    float temperature = 0.0f;
    float humidity = 0.0f;
    float continental = 0.0f;
    float erosion = 0.0f;
    float ridges = 0.0f;
    float weirdness = 0.0f;
    float river = 0.0f;       // 0 = hors rivière, 1 = plein lit
    uint8_t topTile = 0;      // tuile de surface (pour LOD lointain / maillage)
    uint8_t sideTile = 0;
};

inline uint64_t chunkKey(int cx, int cz) { return (uint64_t(uint32_t(cx)) << 32) | uint32_t(cz); }
inline int chunkKeyX(uint64_t k) { return int32_t(uint32_t(k >> 32)); }
inline int chunkKeyZ(uint64_t k) { return int32_t(uint32_t(k)); }
inline uint64_t packPos(int x, int y, int z) {
    return (uint64_t(uint16_t(int16_t(x))) << 48) | (uint64_t(uint16_t(int16_t(z))) << 32) | uint32_t(y);
}
inline int unpackX(uint64_t k) { return int16_t(uint16_t(k >> 48)); }
inline int unpackZ(uint64_t k) { return int16_t(uint16_t((k >> 32) & 0xffff)); }
inline int unpackY(uint64_t k) { return int(k & 0xffffffffu); }

struct Chunk {
    int cx = 0, cz = 0;
    bool generated = false;
    bool lit = false;
    bool meshDirty = true;
    bool meshBuilt = false;
    uint32_t meshRevision = 0;
    std::array<uint8_t, CHUNK_VOLUME> blocks{};
    std::array<uint8_t, CHUNK_VOLUME> sky{};
    std::array<uint8_t, CHUNK_VOLUME> blk{};
    std::array<uint8_t, CHUNK_W * CHUNK_W> biomes{}; // biome par colonne (0..CHUNK_W^2-1), pour teintes et LOD
    int maxY = 0;                                    // plus haute couche non vide (borne le maillage)
    std::vector<Vertex> solidMesh, waterMesh;
    inline int idx(int x, int y, int z) const { return (y * CHUNK_W + z) * CHUNK_W + x; }
    inline int colIdx(int x, int z) const { return z * CHUNK_W + x; }
};

struct Beacon {
    BlockPos pos;
    std::vector<uint64_t> links;
};

struct EditEntry { int32_t x, y, z; uint8_t block; };

struct LightNode { int32_t x; int16_t y; int32_t z; uint8_t level; };

struct RaycastHit {
    bool hit = false;
    BlockPos block;
    int nx = 0, ny = 0, nz = 0;
    float dist = 0;
    uint8_t blockId = BLOCK_AIR;
};

enum class WeaveResult : uint8_t { Linked, NoBeacon, NoTarget, TooFar };
enum class EchoAction : uint8_t { None, WeaveReady, WeaveTooFar, SurgeReady };

class World {
public:
    explicit World(uint32_t seed = 0);
    void reset(uint32_t seed);
    uint32_t seed() const { return seed_; }

    // --- génération / terrain ---
    TerrainColumn terrainAt(int wx, int wz) const;
    Biome biomeAt(int wx, int wz) const { return terrainAt(wx, wz).biome; }
    int heightAt(int wx, int wz) const { return terrainAt(wx, wz).height; }
    // Biome d'une colonne chargée (sans recalcul de bruit), ou Plaines si chunk absent.
    Biome loadedBiomeAt(int wx, int wz) const;
    // Renseigne la tuile de surface et la teinte d'herbe/feuillage pour un LOD lointain.
    void lodSurfaceAt(int wx, int wz, TerrainColumn& out) const { out = terrainAt(wx, wz); }
    Vec3 findSpawn();
    int findGroundY(int wx, int wz, int fromY = WORLD_H - 1) const; // sol chargé le plus haut avec 2 cases d'air

    // --- accès chunks ---
    std::unordered_map<uint64_t, std::unique_ptr<Chunk>>& chunks() { return chunks_; }
    const std::unordered_map<uint64_t, std::unique_ptr<Chunk>>& chunks() const { return chunks_; }
    Chunk* getChunk(int cx, int cz);
    const Chunk* getChunk(int cx, int cz) const;
    bool isChunkGenerated(int cx, int cz) const;
    bool isBlockLoaded(int x, int z) const;
    uint8_t getBlock(int x, int y, int z) const;
    bool surfaceCaveOpening(int wx, int wz) const; // entrée de grotte débouchant en surface (repérage)
    uint8_t getSky(int x, int y, int z) const;
    uint8_t getBlk(int x, int y, int z) const;
    bool setBlock(int x, int y, int z, uint8_t id, bool record = true);
    bool setBlockNoLight(int x, int y, int z, uint8_t id, bool record = true); // pour tests/édition brute (sans propagation)
    bool columnSheltered(int x, int z, int y) const; // vraie si de la matière bloque le ciel au-dessus de y

    // --- streaming ---
    void update(int centerCx, int centerCz, int renderDistance, float budgetMs);
    void forceGenerate(int cx, int cz); // génération immédiate (hors file)
    float loadingProgress() const { return loadingProgress_; }
    int loadedChunkCount() const { return int(chunks_.size()); }
    int desiredChunkCount() const { return desiredTotal_; }
    int meshRadius() const { return renderDist_; }
    int centerCx() const { return centerCx_; }
    int centerCz() const { return centerCz_; }
    bool lightQueuesEmpty() const { return skyRemoveQ_.empty() && skyAddQ_.empty() && blkRemoveQ_.empty() && blkAddQ_.empty(); }
    int pendingLightNodes() const { return int(skyRemoveQ_.size() + skyAddQ_.size() + blkRemoveQ_.size() + blkAddQ_.size()); }
    bool spawnChunkReady(int cx, int cz) const;

    // --- sauvegarde des modifications ---
    const std::unordered_map<uint64_t, uint8_t>& edits() const { return edits_; }
    std::vector<EditEntry> exportEdits() const;
    void importEdits(const std::vector<EditEntry>& edits);
    void clearWorldData();

    // --- raycast ---
    RaycastHit raycast(Vec3 origin, Vec3 dir, float maxDist) const;

    // --- Tissage d'Écho ---
    const Beacon* findBeacon(BlockPos p) const;
    bool isBeaconLinked(BlockPos p) const;
    EchoAction echoActionNear(Vec3 playerFeet, BlockPos* outBeacon = nullptr, BlockPos* outTarget = nullptr) const;
    WeaveResult tryWeave(Vec3 playerFeet, BlockPos& outA, BlockPos& outB);
    bool teleportTarget(BlockPos from, BlockPos& outTo) const;
    bool isInDome(Vec3 pos, float radius = 8.0f, BlockPos* which = nullptr) const;
    std::vector<std::pair<BlockPos, BlockPos>> beaconLinks() const;
    const std::unordered_map<uint64_t, Beacon>& beacons() const { return beacons_; }
    void importBeacon(BlockPos pos, const std::vector<BlockPos>& links);
    void clearBeacons();
    size_t activeBeaconCount() const;

    // Stats de diagnostic
    uint64_t totalGenerated() const { return totalGenerated_; }

private:
    TerrainColumn computeTerrainAt(int wx, int wz) const;
    struct ColCacheEntry {
        int32_t x = INT32_MIN, z = 0;
        TerrainColumn col;
    };
    mutable std::vector<ColCacheEntry> colCache_;
    void generateChunk(Chunk& c);
    void initChunkLighting(Chunk& c);
    void applySavedEditsToChunk(Chunk& c);
    void applySavedEditsToChunkPublic(Chunk& c) { applySavedEditsToChunk(c); }
    void processLightQueues(int maxSteps);
    void rebuildStreamQueues();
    void markBlockCellDirty(int x, int y, int z);
    void markLightCellDirty(int x, int y, int z);
    void markMeshDirtyAt(int x, int z);
    void removeBlkLightAt(int x, int y, int z);
    void recomputeSkyColumn(int x, int z);
    void drainSkyRemove(int* steps = nullptr);
    void drainSkyAdd(int* steps = nullptr);
    void drainBlkRemove(int* steps = nullptr);
    void drainBlkAdd(int* steps = nullptr);
    void flushAllLight();
    void enqueueNeighborSources(int x, int y, int z);
    void addBeaconNode(BlockPos p);
    void removeBeaconNode(BlockPos p);
    bool findWeaveTarget(BlockPos a, BlockPos* outB) const;

    uint32_t seed_ = 0;
    Noise noise_;
    std::unordered_map<uint64_t, std::unique_ptr<Chunk>> chunks_;
    std::unordered_map<uint64_t, uint8_t> edits_;
    std::unordered_map<uint64_t, Beacon> beacons_;

    std::deque<LightNode> skyRemoveQ_, skyAddQ_, blkRemoveQ_, blkAddQ_;
    std::vector<LightNode> pendingSkyAdds_;

    int centerCx_ = 0, centerCz_ = 0, renderDist_ = 4;
    bool streamingInit_ = false;
    std::vector<std::pair<int, int>> genQueue_;
    size_t genCursor_ = 0;
    int desiredTotal_ = 0;
    float loadingProgress_ = 0.0f;
    uint64_t totalGenerated_ = 0;
};

} // namespace aetheria

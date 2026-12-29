#pragma once
#include <cstdint>

namespace aetheria {

constexpr int CHUNK_W = 16;
constexpr int WORLD_H = 128;
constexpr int SEA_LEVEL = 44;
constexpr int CHUNK_VOLUME = CHUNK_W * CHUNK_W * WORLD_H;
// Distance de rendu maximale (chunks, LOD lointain compris).
constexpr int MAX_RENDER_DIST = 16;
// Rayon maximal des chunks détaillés (maillage fin, arbres, flore) autour du joueur.
// Au-delà, le paysage est prolongé par le LOD lointain jusqu'à MAX_RENDER_DIST.
constexpr int MAX_DETAIL_DIST = 8;

// Index des tuiles dans l'atlas de terrain (8x8 tuiles de 32x32 px).
enum TileId : uint8_t {
    TILE_GRASS_TOP = 0, TILE_GRASS_SIDE, TILE_DIRT, TILE_STONE, TILE_DEEPSTONE, TILE_SAND,
    TILE_SANDSTONE_TOP, TILE_SANDSTONE_SIDE, TILE_GRAVEL, TILE_WATER, TILE_WOOD_SIDE, TILE_WOOD_TOP,
    TILE_LEAVES, TILE_PLANKS, TILE_CRAFT_TOP, TILE_CRAFT_SIDE, TILE_SNOW, TILE_STONE_BRICK,
    TILE_BASALT, TILE_EMBER, TILE_COAL_ORE, TILE_IRON_ORE, TILE_AETHER_ORE, TILE_AETHER_BLOCK,
    TILE_LAMP, TILE_TORCH, TILE_BUSH, TILE_TALLGRASS, TILE_MOONSHROOM, TILE_CACTUS_TOP,
    TILE_CACTUS_SIDE, TILE_BEDROCK, TILE_BEACON_SIDE, TILE_BEACON_TOP,
    TILE_PODZOL_TOP, TILE_PODZOL_SIDE, TILE_MOSS_TOP, TILE_MOSS_SIDE, TILE_MUD, TILE_ICE, TILE_MOSSY_STONE,
    TILE_SPRUCE_LOG_SIDE, TILE_SPRUCE_LOG_TOP, TILE_CHERRY_LOG_SIDE, TILE_CHERRY_LOG_TOP,
    TILE_ACACIA_LOG_SIDE, TILE_ACACIA_LOG_TOP, TILE_MANGROVE_LOG_SIDE, TILE_MANGROVE_LOG_TOP,
    TILE_MUSH_STEM, TILE_MUSH_CAP,
    TILE_REED, TILE_FERN, TILE_FLOWER_RED, TILE_FLOWER_BLUE, TILE_FLOWER_PINK, TILE_FLOWER_GOLD,
    TILE_DRY_BUSH, TILE_LILY, TILE_KELP, TILE_VINE, TILE_MOSS_CARPET,
    TILE_COUNT
};

enum BlockId : uint8_t {
    BLOCK_AIR = 0, BLOCK_GRASS, BLOCK_DIRT, BLOCK_STONE, BLOCK_DEEPSTONE, BLOCK_SAND, BLOCK_SANDSTONE,
    BLOCK_GRAVEL, BLOCK_WATER, BLOCK_LOG, BLOCK_LEAVES, BLOCK_PLANKS, BLOCK_CRAFT_TABLE, BLOCK_SNOW,
    BLOCK_STONE_BRICK, BLOCK_BASALT, BLOCK_EMBER, BLOCK_COAL_ORE, BLOCK_IRON_ORE, BLOCK_AETHER_ORE,
    BLOCK_AETHER_BLOCK, BLOCK_LAMP, BLOCK_TORCH, BLOCK_BUSH, BLOCK_TALLGRASS, BLOCK_MOONSHROOM,
    BLOCK_CACTUS, BLOCK_BEDROCK, BLOCK_BEACON,
    BLOCK_PODZOL, BLOCK_MOSS_BLOCK, BLOCK_MUD, BLOCK_ICE, BLOCK_MOSSY_STONE,
    BLOCK_SPRUCE_LOG, BLOCK_CHERRY_LOG, BLOCK_ACACIA_LOG, BLOCK_MANGROVE_LOG,
    BLOCK_MUSH_STEM, BLOCK_MUSH_CAP,
    BLOCK_REED, BLOCK_FERN, BLOCK_FLOWER_RED, BLOCK_FLOWER_BLUE, BLOCK_FLOWER_PINK, BLOCK_FLOWER_GOLD,
    BLOCK_DRY_BUSH, BLOCK_LILY, BLOCK_KELP, BLOCK_VINE, BLOCK_MOSS_CARPET,
    BLOCK_COUNT
};

enum ToolClass : uint8_t { TOOL_ANY = 0, TOOL_PICK = 1 };

struct BlockDef {
    const char* name;
    uint8_t top, side, bottom;
    bool solid;
    bool opaque;
    bool plant;
    bool liquid;
    bool cutout;
    uint8_t opacity;   // absorption de la lumière du ciel en colonne (15 = opaque)
    uint8_t light;     // émission de lumière de bloc (0..15)
    uint8_t tool;
    float hardness;    // secondes à mains nues ; < 0 = indestructible
    uint16_t dropItem;
    uint8_t dropMin, dropMax, dropChance; // dropChance en %
    bool targetable;
};

const BlockDef& blockDef(uint8_t id);
inline bool blockSolid(uint8_t id) { return blockDef(id).solid; }
inline bool blockOpaque(uint8_t id) { return blockDef(id).opaque; }
inline bool blockTargetable(uint8_t id) { const auto& d = blockDef(id); return id != BLOCK_AIR && d.targetable; }
inline float blockBreakTime(uint8_t id, int pickTier) {
    const auto& d = blockDef(id);
    if (d.hardness < 0) return 1e9f;
    float t = d.hardness;
    if (d.tool == TOOL_PICK) {
        static const float mult[4] = {1.0f, 0.62f, 0.42f, 0.30f};
        t *= mult[pickTier < 0 ? 0 : (pickTier > 3 ? 3 : pickTier)];
    }
    return t;
}

} // namespace aetheria

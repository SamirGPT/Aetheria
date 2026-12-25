#include "blocks.hpp"
#include "items.hpp"
#include <array>

namespace aetheria {

static const std::array<BlockDef, BLOCK_COUNT> kBlocks = {{
    // name, top, side, bottom, solid, opaque, plant, liquid, cutout, opacity, light, tool, hardness, dropItem, min, max, chance, targetable
    {"Air", TILE_STONE, TILE_STONE, TILE_STONE, false, false, false, false, false, 0, 0, TOOL_ANY, 0.0f, ITEM_NONE, 0, 0, 0, false},
    {"Herbe d'Émeraude", TILE_GRASS_TOP, TILE_GRASS_SIDE, TILE_DIRT, true, true, false, false, false, 15, 0, TOOL_ANY, 0.72f, ITEM_DIRT, 1, 1, 100, true},
    {"Terre-Racine", TILE_DIRT, TILE_DIRT, TILE_DIRT, true, true, false, false, false, 15, 0, TOOL_ANY, 0.55f, ITEM_DIRT, 1, 1, 100, true},
    {"Roche de Brume", TILE_STONE, TILE_STONE, TILE_STONE, true, true, false, false, false, 15, 0, TOOL_PICK, 2.0f, ITEM_STONE, 1, 1, 100, true},
    {"Roche des Profondeurs", TILE_DEEPSTONE, TILE_DEEPSTONE, TILE_DEEPSTONE, true, true, false, false, false, 15, 0, TOOL_PICK, 2.7f, ITEM_DEEPSTONE, 1, 1, 100, true},
    {"Sable de Cuivre", TILE_SAND, TILE_SAND, TILE_SAND, true, true, false, false, false, 15, 0, TOOL_ANY, 0.5f, ITEM_SAND, 1, 1, 100, true},
    {"Grès Strié", TILE_SANDSTONE_TOP, TILE_SANDSTONE_SIDE, TILE_SANDSTONE_TOP, true, true, false, false, false, 15, 0, TOOL_PICK, 1.6f, ITEM_SANDSTONE, 1, 1, 100, true},
    {"Gravier Lunaire", TILE_GRAVEL, TILE_GRAVEL, TILE_GRAVEL, true, true, false, false, false, 15, 0, TOOL_ANY, 0.65f, ITEM_GRAVEL, 1, 1, 100, true},
    {"Eau", TILE_WATER, TILE_WATER, TILE_WATER, false, false, false, true, false, 1, 0, TOOL_ANY, 0.0f, ITEM_NONE, 0, 0, 0, false},
    {"Bois-Sève", TILE_WOOD_TOP, TILE_WOOD_SIDE, TILE_WOOD_TOP, true, true, false, false, false, 15, 0, TOOL_ANY, 1.65f, ITEM_LOG, 1, 1, 100, true},
    {"Feuilles d'Ambre", TILE_LEAVES, TILE_LEAVES, TILE_LEAVES, true, false, false, false, true, 1, 0, TOOL_ANY, 0.25f, ITEM_FIBER, 1, 1, 35, true},
    {"Planches de Sève", TILE_PLANKS, TILE_PLANKS, TILE_PLANKS, true, true, false, false, false, 15, 0, TOOL_ANY, 1.1f, ITEM_PLANKS, 1, 1, 100, true},
    {"Établi d'Écho", TILE_CRAFT_TOP, TILE_CRAFT_SIDE, TILE_PLANKS, true, true, false, false, false, 15, 0, TOOL_ANY, 1.3f, ITEM_CRAFT_TABLE, 1, 1, 100, true},
    {"Neige d'Éther", TILE_SNOW, TILE_SNOW, TILE_SNOW, true, true, false, false, false, 15, 0, TOOL_ANY, 0.4f, ITEM_SNOW, 1, 1, 100, true},
    {"Pierre Taillée", TILE_STONE_BRICK, TILE_STONE_BRICK, TILE_STONE_BRICK, true, true, false, false, false, 15, 0, TOOL_PICK, 1.8f, ITEM_STONE_BRICK, 1, 1, 100, true},
    {"Basalte", TILE_BASALT, TILE_BASALT, TILE_BASALT, true, true, false, false, false, 15, 0, TOOL_PICK, 2.0f, ITEM_BASALT, 1, 1, 100, true},
    {"Braise-Mère", TILE_EMBER, TILE_EMBER, TILE_EMBER, true, true, false, false, false, 15, 10, TOOL_PICK, 2.2f, ITEM_EMBER, 1, 1, 100, true},
    {"Minerai de Charbon", TILE_COAL_ORE, TILE_COAL_ORE, TILE_COAL_ORE, true, true, false, false, false, 15, 0, TOOL_PICK, 2.2f, ITEM_COAL, 1, 2, 100, true},
    {"Minerai de Fer", TILE_IRON_ORE, TILE_IRON_ORE, TILE_IRON_ORE, true, true, false, false, false, 15, 0, TOOL_PICK, 2.6f, ITEM_IRON, 1, 2, 100, true},
    {"Minerai d'Aether", TILE_AETHER_ORE, TILE_AETHER_ORE, TILE_AETHER_ORE, true, true, false, false, false, 15, 8, TOOL_PICK, 3.0f, ITEM_AETHER_SHARD, 1, 2, 100, true},
    {"Cristal d'Aether", TILE_AETHER_BLOCK, TILE_AETHER_BLOCK, TILE_AETHER_BLOCK, true, true, false, false, false, 15, 12, TOOL_PICK, 2.4f, ITEM_AETHER_BLOCK, 1, 1, 100, true},
    {"Lampe de Sève", TILE_LAMP, TILE_LAMP, TILE_LAMP, true, true, false, false, false, 15, 15, TOOL_ANY, 0.8f, ITEM_LAMP, 1, 1, 100, true},
    {"Torche d'Écho", TILE_TORCH, TILE_TORCH, TILE_TORCH, false, false, true, false, true, 0, 14, TOOL_ANY, 0.05f, ITEM_TORCH, 1, 1, 100, true},
    {"Buisson de Sève", TILE_BUSH, TILE_BUSH, TILE_BUSH, false, false, true, false, true, 0, 0, TOOL_ANY, 0.1f, ITEM_BERRY, 1, 2, 100, true},
    {"Herbe d'Éther", TILE_TALLGRASS, TILE_TALLGRASS, TILE_TALLGRASS, false, false, true, false, true, 0, 0, TOOL_ANY, 0.05f, ITEM_FIBER, 1, 1, 25, true},
    {"Champignon-Lune", TILE_MOONSHROOM, TILE_MOONSHROOM, TILE_MOONSHROOM, false, false, true, false, true, 0, 5, TOOL_ANY, 0.08f, ITEM_MUSHROOM, 1, 1, 100, true},
    {"Cactus-Lune", TILE_CACTUS_TOP, TILE_CACTUS_SIDE, TILE_CACTUS_TOP, true, true, false, false, false, 15, 0, TOOL_ANY, 0.5f, ITEM_FIBER, 1, 2, 100, true},
    {"Socle du Monde", TILE_BEDROCK, TILE_BEDROCK, TILE_BEDROCK, true, true, false, false, false, 15, 0, TOOL_PICK, -1.0f, ITEM_NONE, 0, 0, 0, true},
    {"Balise d'Écho", TILE_BEACON_TOP, TILE_BEACON_SIDE, TILE_BEACON_TOP, true, true, false, false, false, 15, 14, TOOL_PICK, 1.6f, ITEM_BEACON, 1, 1, 100, true},
}};

const BlockDef& blockDef(uint8_t id) {
    if (id >= BLOCK_COUNT) return kBlocks[0];
    return kBlocks[id];
}

} // namespace aetheria

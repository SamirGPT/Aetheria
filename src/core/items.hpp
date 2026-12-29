#pragma once
#include <cstdint>
#include "blocks.hpp"

namespace aetheria {

enum ItemId : uint16_t {
    ITEM_NONE = 0,
    ITEM_GRASS, ITEM_DIRT, ITEM_STONE, ITEM_DEEPSTONE, ITEM_SAND, ITEM_SANDSTONE, ITEM_GRAVEL, ITEM_LOG,
    ITEM_LEAVES, ITEM_PLANKS, ITEM_CRAFT_TABLE, ITEM_SNOW, ITEM_STONE_BRICK, ITEM_BASALT, ITEM_EMBER,
    ITEM_COAL_ORE, ITEM_IRON_ORE, ITEM_AETHER_ORE, ITEM_AETHER_BLOCK, ITEM_LAMP, ITEM_TORCH, ITEM_CACTUS,
    ITEM_BEACON,
    ITEM_STICK, ITEM_COAL, ITEM_IRON, ITEM_AETHER_SHARD, ITEM_FIBER, ITEM_LUMEN_DUST, ITEM_SHADOW_SHARD,
    ITEM_BERRY, ITEM_MEAT, ITEM_MUSHROOM,
    ITEM_SPRUCE_LOG, ITEM_CHERRY_LOG, ITEM_ACACIA_LOG, ITEM_MANGROVE_LOG,
    ITEM_COUNT
};

// Icônes spéciales dans l'atlas d'objets (cellules 8x8 de 32 px).
enum SpecialIcon : uint8_t {
    ICON_ARROW = 35, ICON_CROSS, ICON_ELAN, ICON_GEAR, ICON_EYE, ICON_HAND,
    ICON_SEVE = 48, ICON_HEART, ICON_FOOD, ICON_SUN, ICON_MOON, ICON_PICK, ICON_SWORD, ICON_ARMOR,
    ICON_LOGO, ICON_FILAMENT, ICON_SACK, ICON_PAUSE, ICON_LOCK, ICON_BOOK, ICON_DROP, ICON_STAR
};

struct ItemDef {
    const char* name;
    uint8_t icon;
    uint8_t placeBlock; // 0 si non plaçable
    uint8_t food;       // points de faim rendus
    uint8_t seve;       // points de Sève rendus
    uint16_t maxStack;
};

const ItemDef& itemDef(uint16_t id);
inline bool itemIsPlaceable(uint16_t id) { return id != 0 && id < ITEM_COUNT && itemDef(id).placeBlock != 0; }
int itemIdForBlock(uint8_t block);

} // namespace aetheria

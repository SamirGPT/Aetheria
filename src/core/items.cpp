#include "items.hpp"
#include <array>

namespace aetheria {

// L'icône de base d'un objet est son propre identifiant (cellule 0..ITEM_COUNT-1).
static const std::array<ItemDef, ITEM_COUNT> kItems = {{
    {"Vide", 0, BLOCK_AIR, 0, 0, 64},
    {"Herbe d'Émeraude", ITEM_GRASS, BLOCK_GRASS, 0, 0, 64},
    {"Terre-Racine", ITEM_DIRT, BLOCK_DIRT, 0, 0, 64},
    {"Roche de Brume", ITEM_STONE, BLOCK_STONE, 0, 0, 64},
    {"Roche des Profondeurs", ITEM_DEEPSTONE, BLOCK_DEEPSTONE, 0, 0, 64},
    {"Sable de Cuivre", ITEM_SAND, BLOCK_SAND, 0, 0, 64},
    {"Grès Strié", ITEM_SANDSTONE, BLOCK_SANDSTONE, 0, 0, 64},
    {"Gravier Lunaire", ITEM_GRAVEL, BLOCK_GRAVEL, 0, 0, 64},
    {"Bois-Sève", ITEM_LOG, BLOCK_LOG, 0, 0, 64},
    {"Feuilles d'Ambre", ITEM_LEAVES, BLOCK_LEAVES, 0, 0, 64},
    {"Planches de Sève", ITEM_PLANKS, BLOCK_PLANKS, 0, 0, 64},
    {"Établi d'Écho", ITEM_CRAFT_TABLE, BLOCK_CRAFT_TABLE, 0, 0, 64},
    {"Neige d'Éther", ITEM_SNOW, BLOCK_SNOW, 0, 0, 64},
    {"Pierre Taillée", ITEM_STONE_BRICK, BLOCK_STONE_BRICK, 0, 0, 64},
    {"Basalte", ITEM_BASALT, BLOCK_BASALT, 0, 0, 64},
    {"Braise-Mère", ITEM_EMBER, BLOCK_EMBER, 0, 0, 64},
    {"Minerai de Charbon", ITEM_COAL_ORE, BLOCK_COAL_ORE, 0, 0, 64},
    {"Minerai de Fer", ITEM_IRON_ORE, BLOCK_IRON_ORE, 0, 0, 64},
    {"Minerai d'Aether", ITEM_AETHER_ORE, BLOCK_AETHER_ORE, 0, 0, 64},
    {"Cristal d'Aether", ITEM_AETHER_BLOCK, BLOCK_AETHER_BLOCK, 0, 0, 64},
    {"Lampe de Sève", ITEM_LAMP, BLOCK_LAMP, 0, 0, 64},
    {"Torche d'Écho", ITEM_TORCH, BLOCK_TORCH, 0, 0, 64},
    {"Cactus-Lune", ITEM_CACTUS, BLOCK_CACTUS, 0, 0, 64},
    {"Balise d'Écho", ITEM_BEACON, BLOCK_BEACON, 0, 0, 64},
    {"Bâton de Sève", ITEM_STICK, BLOCK_AIR, 0, 0, 64},
    {"Charbon d'Écho", ITEM_COAL, BLOCK_AIR, 0, 0, 64},
    {"Lingot de Fer", ITEM_IRON, BLOCK_AIR, 0, 0, 64},
    {"Éclat d'Aether", ITEM_AETHER_SHARD, BLOCK_AIR, 0, 0, 64},
    {"Fibre d'Éther", ITEM_FIBER, BLOCK_AIR, 0, 0, 64},
    {"Poussière Lumineuse", ITEM_LUMEN_DUST, BLOCK_AIR, 0, 0, 64},
    {"Éclat d'Ombre", ITEM_SHADOW_SHARD, BLOCK_AIR, 0, 0, 64},
    {"Baie de Sève", ITEM_BERRY, BLOCK_AIR, 4, 25, 64},
    {"Viande de Trotteur", ITEM_MEAT, BLOCK_AIR, 10, 0, 64},
    {"Champignon-Lune", ITEM_MUSHROOM, BLOCK_AIR, 3, 5, 64},
    {"Bois de Sapin", 41, BLOCK_SPRUCE_LOG, 0, 0, 64},
    {"Bois de Cerisier", 42, BLOCK_CHERRY_LOG, 0, 0, 64},
    {"Bois d'Acacia", 43, BLOCK_ACACIA_LOG, 0, 0, 64},
    {"Bois de Palétuvier", 44, BLOCK_MANGROVE_LOG, 0, 0, 64},
}};

const ItemDef& itemDef(uint16_t id) {
    if (id >= ITEM_COUNT) return kItems[0];
    return kItems[id];
}

int itemIdForBlock(uint8_t block) {
    for (int i = 1; i < ITEM_COUNT; ++i) if (kItems[i].placeBlock == block) return i;
    return 0;
}

} // namespace aetheria

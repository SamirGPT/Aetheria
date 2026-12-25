#pragma once
#include <array>
#include <cstdint>
#include "items.hpp"

namespace aetheria {

struct ItemStack {
    uint16_t id = 0;
    uint16_t count = 0;
    bool empty() const { return id == 0 || count == 0; }
};

struct Tiers {
    uint8_t pick = 0;   // 0 mains, 1 pierre, 2 fer, 3 Aether
    uint8_t sword = 0;
    uint8_t armor = 0;  // 0 fibre, 1 fibre, 2 fer, 3 Aether
};

struct Inventory {
    static constexpr int HOTBAR = 9;
    static constexpr int BAG = 27;
    static constexpr int SLOTS = HOTBAR + BAG;
    std::array<ItemStack, SLOTS> slots{};
    int selected = 0;

    void clear();
    int add(uint16_t id, int count);           // renvoie le reste non ajouté
    int count(uint16_t id) const;              // total (sac + barre)
    bool remove(uint16_t id, int count);       // retire count unités réparties
    bool consumeSelected(int n = 1);
    void swapSlots(int a, int b);
    ItemStack& held() { return slots[selected]; }
    const ItemStack& held() const { return slots[selected]; }
};

struct Recipe {
    const char* name;
    uint16_t out = 0;
    uint8_t outCount = 0;
    struct Ing { uint16_t id; uint8_t count; };
    Ing ings[4]{};
    uint8_t ingCount = 0;
    bool needsTable = false;
    uint8_t kind = 0;       // 0 = objet, 1 = amélioration d'équipement
    uint8_t upgradeSlot = 0; // 0 pioche, 1 épée, 2 armure
    uint8_t tier = 0;
    uint8_t icon = 0;       // icône d'atlas d'objets (ICON_PICK, ICON_SWORD, ICON_ARMOR pour les améliorations)
};

const Recipe* recipes();
int recipeCount();
int upgradeTierFor(const Tiers& t, int kind); // kind 0 pick, 1 sword, 2 armor
bool recipeVisible(const Recipe& r, const Tiers& t);
bool recipeCraftable(const Recipe& r, const Inventory& inv, const Tiers& t, bool nearTable, bool freeCraft);
// Renvoie true si fabriqué ; met à jour inv et tiers.
bool craftRecipe(const Recipe& r, Inventory& inv, Tiers& t, bool nearTable, bool freeCraft);
const char* recipeIngredientsText(const Recipe& r, const Tiers& t); // statique, usage immédiat

} // namespace aetheria

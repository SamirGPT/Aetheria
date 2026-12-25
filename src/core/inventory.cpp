#include "inventory.hpp"
#include <cstdio>
#include <cstring>
#include <algorithm>

namespace aetheria {

void Inventory::clear() {
    for (auto& s : slots) s = {};
    selected = 0;
}

int Inventory::add(uint16_t id, int n) {
    if (id == 0 || n <= 0) return n;
    uint16_t maxStack = itemDef(id).maxStack;
    // 1. compléter les piles existantes
    for (auto& s : slots) {
        if (s.id == id && s.count < maxStack) {
            int take = std::min<int>(n, maxStack - s.count);
            s.count = uint16_t(s.count + take);
            n -= take;
            if (n == 0) return 0;
        }
    }
    // 2. piles vides (hotbar d'abord)
    for (auto& s : slots) {
        if (s.empty()) {
            int take = std::min<int>(n, maxStack);
            s.id = id; s.count = uint16_t(take);
            n -= take;
            if (n == 0) return 0;
        }
    }
    return n;
}

int Inventory::count(uint16_t id) const {
    int total = 0;
    for (const auto& s : slots) if (s.id == id) total += s.count;
    return total;
}

bool Inventory::remove(uint16_t id, int n) {
    if (n <= 0) return true;
    if (count(id) < n) return false;
    // retire d'abord depuis le sac, puis la barre
    for (int pass = 0; pass < 2 && n > 0; ++pass) {
        int begin = pass == 0 ? HOTBAR : 0;
        int end = pass == 0 ? SLOTS : HOTBAR;
        for (int i = begin; i < end && n > 0; ++i) {
            auto& s = slots[i];
            if (s.id != id) continue;
            int take = std::min<int>(n, s.count);
            s.count = uint16_t(s.count - take);
            n -= take;
            if (s.count == 0) s = {};
        }
    }
    return true;
}

bool Inventory::consumeSelected(int n) {
    auto& s = slots[selected];
    if (s.empty() || s.count < n) return false;
    s.count = uint16_t(s.count - n);
    if (s.count == 0) s = {};
    return true;
}

void Inventory::swapSlots(int a, int b) {
    if (a < 0 || a >= SLOTS || b < 0 || b >= SLOTS || a == b) return;
    std::swap(slots[a], slots[b]);
}

int upgradeTierFor(const Tiers& t, int kind) {
    if (kind == 0) return t.pick;
    if (kind == 1) return t.sword;
    return t.armor;
}

static const Recipe kRecipes[] = {
    // nom, sortie, nb, ingrédients, table, kind, slot, tier, icon
    {"Planches de Sève", ITEM_PLANKS, 4, {{ITEM_LOG, 1}}, 1, false, 0, 0, 0, 0},
    {"Bâton de Sève", ITEM_STICK, 4, {{ITEM_PLANKS, 2}}, 1, false, 0, 0, 0, 0},
    {"Établi d'Écho", ITEM_CRAFT_TABLE, 1, {{ITEM_PLANKS, 4}}, 1, false, 0, 0, 0, 0},
    {"Torche d'Écho", ITEM_TORCH, 4, {{ITEM_COAL, 1}, {ITEM_STICK, 1}}, 2, false, 0, 0, 0, 0},
    {"Pierre Taillée", ITEM_STONE_BRICK, 4, {{ITEM_STONE, 4}}, 1, false, 0, 0, 0, 0},
    {"Grès Strié", ITEM_SANDSTONE, 1, {{ITEM_SAND, 4}}, 1, false, 0, 0, 0, 0},
    {"Lampe de Sève", ITEM_LAMP, 1, {{ITEM_FIBER, 2}, {ITEM_LUMEN_DUST, 1}, {ITEM_COAL, 1}}, 3, true, 0, 0, 0, 0},
    {"Balise d'Écho", ITEM_BEACON, 1, {{ITEM_AETHER_SHARD, 2}, {ITEM_LUMEN_DUST, 1}, {ITEM_PLANKS, 1}}, 3, true, 0, 0, 0, 0},
    {"Cristal d'Aether", ITEM_AETHER_BLOCK, 1, {{ITEM_AETHER_SHARD, 4}}, 1, true, 0, 0, 0, 0},
    {"Pioche en Pierre", ITEM_NONE, 0, {{ITEM_STONE, 3}, {ITEM_STICK, 2}}, 2, true, 1, 0, 1, ICON_PICK},
    {"Épée en Pierre", ITEM_NONE, 0, {{ITEM_STONE, 2}, {ITEM_STICK, 1}}, 2, true, 1, 1, 1, ICON_SWORD},
    {"Armure en Fibre", ITEM_NONE, 0, {{ITEM_FIBER, 4}, {ITEM_PLANKS, 1}}, 2, true, 1, 2, 1, ICON_ARMOR},
    {"Pioche en Fer", ITEM_NONE, 0, {{ITEM_IRON, 3}, {ITEM_STICK, 1}}, 2, true, 1, 0, 2, ICON_PICK},
    {"Épée en Fer", ITEM_NONE, 0, {{ITEM_IRON, 2}, {ITEM_STICK, 1}}, 2, true, 1, 1, 2, ICON_SWORD},
    {"Armure en Fer", ITEM_NONE, 0, {{ITEM_IRON, 5}}, 1, true, 1, 2, 2, ICON_ARMOR},
    {"Pioche d'Aether", ITEM_NONE, 0, {{ITEM_AETHER_SHARD, 3}, {ITEM_IRON, 1}}, 2, true, 1, 0, 3, ICON_PICK},
    {"Épée d'Aether", ITEM_NONE, 0, {{ITEM_AETHER_SHARD, 2}, {ITEM_LUMEN_DUST, 1}}, 2, true, 1, 1, 3, ICON_SWORD},
    {"Armure d'Aether", ITEM_NONE, 0, {{ITEM_AETHER_SHARD, 4}, {ITEM_LUMEN_DUST, 2}}, 2, true, 1, 2, 3, ICON_ARMOR},
};

const Recipe* recipes() { return kRecipes; }
int recipeCount() { return int(sizeof(kRecipes) / sizeof(kRecipes[0])); }

bool recipeVisible(const Recipe& r, const Tiers& t) {
    if (r.kind == 0) return true;
    int cur = upgradeTierFor(t, r.upgradeSlot);
    return cur == int(r.tier) - 1;
}

bool recipeCraftable(const Recipe& r, const Inventory& inv, const Tiers& t, bool nearTable, bool freeCraft) {
    if (!recipeVisible(r, t)) return false;
    if (freeCraft) return true;
    if (r.needsTable && !nearTable) return false;
    for (int i = 0; i < r.ingCount; ++i) {
        if (inv.count(r.ings[i].id) < r.ings[i].count) return false;
    }
    return true;
}

bool craftRecipe(const Recipe& r, Inventory& inv, Tiers& t, bool nearTable, bool freeCraft) {
    if (!recipeCraftable(r, inv, t, nearTable, freeCraft)) return false;
    if (!freeCraft) {
        for (int i = 0; i < r.ingCount; ++i) inv.remove(r.ings[i].id, r.ings[i].count);
    }
    if (r.kind == 0) {
        int leftover = inv.add(r.out, r.outCount);
        (void)leftover; // si le sac est plein, l'objet est perdu (limite documentée)
    } else if (r.kind == 1) {
        if (r.upgradeSlot == 0) t.pick = r.tier;
        else if (r.upgradeSlot == 1) t.sword = r.tier;
        else t.armor = r.tier;
    }
    return true;
}

const char* recipeIngredientsText(const Recipe& r, const Tiers& t) {
    static char buf[160];
    if (r.kind == 1) {
        int cur = upgradeTierFor(t, r.upgradeSlot);
        const char* names[4] = {"Mains nues", "Pierre", "Fer", "Aether"};
        std::snprintf(buf, sizeof(buf), "Niveau %d → %s (actuel : %s)", int(r.tier), names[r.tier], names[cur]);
        return buf;
    }
    buf[0] = 0;
    size_t len = 0;
    for (int i = 0; i < r.ingCount; ++i) {
        int have = 0;
        (void)have;
        len += size_t(std::snprintf(buf + len, sizeof(buf) - len, "%s%dx %s", i ? ", " : "", int(r.ings[i].count), itemDef(r.ings[i].id).name));
        if (len >= sizeof(buf) - 1) break;
    }
    return buf;
}

} // namespace aetheria

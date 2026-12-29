#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "world.hpp"
#include "items.hpp"

namespace aetheria {

enum CreatureType : uint8_t {
    CR_TROTTER = 0,   // Trotteur des plaines (passif quadrupède)
    CR_LUMIBICHE = 1, // Lumibiche (passif volant lumineux)
    CR_RODEUR = 2,    // Rôdeur d'Ombre (hostile terrestre)
    CR_VOLANCIEL = 3, // Volanciel (hostile volant)
    CR_DROP = 4,      // Objet au sol
    CR_LIEVRE = 5,    // Lièvre d'Éther (petit passif bondissant : plaines, savane, toundra)
    CR_CERF = 6,      // Cerf des Brumes (grand passif : forêts, taïgas, cerisiers)
    CR_PAPILLON = 7   // Papillon de Sève (minuscule passif ornemental : fleurs et clairières)
};

struct Entity {
    uint32_t id = 0;
    uint8_t type = CR_TROTTER;
    Vec3 pos{0, 0, 0};   // pieds / centre bas de la boîte
    Vec3 vel{0, 0, 0};
    Vec3 home{0, 0, 0};  // point d'ancrage (volants, territoire)
    float yaw = 0;
    float health = 10, maxHealth = 10;
    float phase = 0;
    float hurtTimer = 0;
    float attackCd = 0;
    float aiTimer = 0;
    float wanderAngle = 0;
    float age = 0;
    float fleeTimer = 0;
    float burnTimer = 0;
    float homeY = 0;
    uint8_t state = 0;        // 0 errance, 1 poursuite, 2 fuite, 3 retraite
    uint16_t item = 0;        // pour CR_DROP
    uint16_t count = 0;
    bool onGround = false;
    bool inWater = false;
    bool hostile = false;
};

struct EntityContext {
    World* world = nullptr;
    Vec3 playerFeet{};
    Vec3 playerEye{};
    bool playerCreative = false;
    bool playerDead = false;
    float dayFactor = 1.0f;
};

struct EntityEvents {
    std::function<void(float damage, const Vec3& source, const char* cause)> hurtPlayer;
    std::function<void(int sound, float vol, float pitch, const Vec3& pos)> sound;
    std::function<void(uint16_t item, uint16_t count, const Vec3& pos, const Vec3& vel)> drop;
};

float entityHalfWidth(uint8_t type);
float entityHeight(uint8_t type);
const char* creatureName(uint8_t type);
uint32_t itemDropColor(uint16_t item);

class EntityManager {
public:
    void reset();
    void update(const EntityContext& ctx, const EntityEvents& ev, float dt);
    // Attaque une entité : applique dégâts + recul. Renvoie true si touchée.
    bool hitEntity(int index, float damage, const Vec3& dir, const Vec3& attackerPos);
    void spawnDrop(uint16_t item, uint16_t count, const Vec3& pos, const Vec3& vel);
    void spawnCreature(uint8_t type, const Vec3& pos);
    int spawnTrotterNear(const Vec3& around, int count = 1);
    int countType(uint8_t type) const;
    int countHostiles() const;
    int countPassives() const;
    std::vector<Entity>& entities() { return entities_; }
    const std::vector<Entity>& entities() const { return entities_; }
    uint32_t totalSpawned() const { return totalSpawned_; }
private:
    float rnd01();
    int spawnAttempt(const EntityContext& ctx);
    std::vector<Entity> entities_;
    uint32_t nextId_ = 1;
    uint32_t rng_ = 0x1234567u;
    float spawnTimer_ = 0.0f;
    uint32_t totalSpawned_ = 0;
};

} // namespace aetheria

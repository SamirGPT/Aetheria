#include "entities.hpp"
#include "physics.hpp"
#include "../audio/audio.hpp"
#include <algorithm>
#include <cmath>

namespace aetheria {

float entityHalfWidth(uint8_t type) {
    switch (type) {
        case CR_TROTTER: return 0.42f;
        case CR_LUMIBICHE: return 0.34f;
        case CR_RODEUR: return 0.48f;
        case CR_VOLANCIEL: return 0.62f;
        case CR_DROP: return 0.2f;
        case CR_LIEVRE: return 0.26f;
        case CR_CERF: return 0.50f;
        case CR_PAPILLON: return 0.16f;
        default: return 0.4f;
    }
}
float entityHeight(uint8_t type) {
    switch (type) {
        case CR_TROTTER: return 1.45f;
        case CR_LUMIBICHE: return 0.95f;
        case CR_RODEUR: return 1.85f;
        case CR_VOLANCIEL: return 1.25f;
        case CR_DROP: return 0.36f;
        case CR_LIEVRE: return 0.66f;
        case CR_CERF: return 2.05f;
        case CR_PAPILLON: return 0.36f;
        default: return 1.0f;
    }
}
const char* creatureName(uint8_t type) {
    switch (type) {
        case CR_TROTTER: return "Trotteur";
        case CR_LUMIBICHE: return "Lumibiche";
        case CR_RODEUR: return "Rôdeur d'Ombre";
        case CR_VOLANCIEL: return "Volanciel";
        case CR_LIEVRE: return "Lièvre d'Éther";
        case CR_CERF: return "Cerf des Brumes";
        case CR_PAPILLON: return "Papillon de Sève";
        default: return "Objet";
    }
}

uint32_t itemDropColor(uint16_t item) {
    switch (item) {
        case ITEM_GRASS: return 0x4EA86Cu;
        case ITEM_DIRT: case ITEM_LOG: case ITEM_STICK: return 0x8C6A4Au;
        case ITEM_STONE: case ITEM_DEEPSTONE: case ITEM_GRAVEL: return 0x9AA0AAu;
        case ITEM_STONE_BRICK: return 0x8890A0u;
        case ITEM_SAND: case ITEM_SANDSTONE: return 0xE0B478u;
        case ITEM_PLANKS: case ITEM_CRAFT_TABLE: return 0xD8B060u;
        case ITEM_LEAVES: return 0xE08A38u;
        case ITEM_SNOW: return 0xE8F2FAu;
        case ITEM_EMBER: return 0xFF7A38u;
        case ITEM_COAL: case ITEM_COAL_ORE: return 0x30303Au;
        case ITEM_IRON: case ITEM_IRON_ORE: return 0xD0B0A0u;
        case ITEM_AETHER_SHARD: case ITEM_AETHER_ORE: case ITEM_AETHER_BLOCK: return 0x54E0F0u;
        case ITEM_LAMP: case ITEM_TORCH: return 0xFFE08Au;
        case ITEM_BEACON: return 0x50D8E8u;
        case ITEM_BERRY: return 0xE04860u;
        case ITEM_MEAT: return 0xC87450u;
        case ITEM_MUSHROOM: return 0x90C8F0u;
        case ITEM_FIBER: return 0x60C078u;
        case ITEM_LUMEN_DUST: return 0xFFE680u;
        case ITEM_SHADOW_SHARD: return 0x8860D0u;
        case ITEM_BASALT: return 0x504A56u;
        case ITEM_CACTUS: return 0x3A8A56u;
        default: return 0xD8C078u;
    }
}

void EntityManager::reset() {
    entities_.clear();
    nextId_ = 1;
    rng_ = 0x1234567u;
    spawnTimer_ = 2.0f;
    totalSpawned_ = 0;
}

float EntityManager::rnd01() {
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    return float(rng_ & 0xFFFFFF) / float(0x1000000);
}

void EntityManager::spawnDrop(uint16_t item, uint16_t count, const Vec3& pos, const Vec3& vel) {
    if (item == 0 || count == 0) return;
    if (entities_.size() > 220) return; // garde-fou
    Entity e;
    e.id = nextId_++;
    e.type = CR_DROP;
    e.pos = pos; e.vel = vel; e.item = item; e.count = count;
    e.yaw = rnd01() * 6.28f;
    e.home = pos;
    entities_.push_back(e);
}

void EntityManager::spawnCreature(uint8_t type, const Vec3& pos) {
    Entity e;
    e.id = nextId_++;
    e.type = type;
    e.pos = pos; e.home = pos;
    e.yaw = rnd01() * 6.28f;
    e.wanderAngle = rnd01() * 6.28f;
    e.aiTimer = 0.5f + rnd01() * 2.0f;
    switch (type) {
        case CR_TROTTER: e.health = e.maxHealth = 14; break;
        case CR_LUMIBICHE: e.health = e.maxHealth = 5; break;
        case CR_RODEUR: e.health = e.maxHealth = 20; e.hostile = true; break;
        case CR_VOLANCIEL: e.health = e.maxHealth = 14; e.hostile = true; break;
        case CR_LIEVRE: e.health = e.maxHealth = 6; break;
        case CR_CERF: e.health = e.maxHealth = 22; break;
        case CR_PAPILLON: e.health = e.maxHealth = 1; break;
        default: e.health = e.maxHealth = 1; break;
    }
    entities_.push_back(e);
    ++totalSpawned_;
}

int EntityManager::spawnTrotterNear(const Vec3& around, int count) {
    int spawned = 0;
    World* w = nullptr;
    (void)w;
    for (int i = 0; i < count; ++i) {
        float ang = rnd01() * 6.28f, rad = 3.0f + rnd01() * 4.0f;
        (void)ang; (void)rad;
    }
    (void)around; (void)spawned;
    return 0;
}

int EntityManager::countType(uint8_t type) const {
    int n = 0; for (auto& e : entities_) if (e.type == type) ++n; return n;
}
int EntityManager::countHostiles() const {
    int n = 0; for (auto& e : entities_) if (e.hostile) ++n; return n;
}
int EntityManager::countPassives() const {
    int n = 0;
    for (auto& e : entities_)
        if (e.type == CR_TROTTER || e.type == CR_LUMIBICHE || e.type == CR_LIEVRE || e.type == CR_CERF) ++n;
    return n;
}

bool EntityManager::hitEntity(int index, float damage, const Vec3& dir, const Vec3& attackerPos) {
    if (index < 0 || index >= int(entities_.size())) return false;
    Entity& e = entities_[index];
    if (e.type == CR_DROP) return false;
    e.health -= damage;
    e.hurtTimer = 0.3f;
    Vec3 d = normalize(Vec3{dir.x, 0.0f, dir.z});
    if (e.type == CR_LUMIBICHE || e.type == CR_VOLANCIEL || e.type == CR_PAPILLON) {
        e.vel += d * 4.0f; e.vel.y += 1.5f;
    } else {
        e.vel.x += d.x * 3.6f; e.vel.z += d.z * 3.6f; e.vel.y = std::max(e.vel.y, 3.0f);
        e.onGround = false;
    }
    if (e.type == CR_TROTTER) e.fleeTimer = 5.0f;
    if (e.type == CR_LIEVRE) e.fleeTimer = 6.0f;
    if (e.type == CR_CERF) e.fleeTimer = 4.5f;
    if (e.type == CR_PAPILLON) e.fleeTimer = 2.5f;
    Vec3 toAtk = attackerPos - e.pos;
    if (e.hostile) { e.aiTimer = 0; e.state = 1; if (lengthSq(toAtk) < 0.01f) e.wanderAngle = rnd01() * 6.28f; }
    return true;
}

static float groundBelow(const World& w, const Vec3& pos, float halfW) {
    // Cherche la surface solide sous l'entité (jusqu'à 14 blocs plus bas).
    int x = int(std::floor(pos.x)), z = int(std::floor(pos.z));
    (void)halfW;
    for (int y = int(std::floor(pos.y)); y >= std::max(0, int(std::floor(pos.y)) - 14); --y) {
        if (blockSolid(w.getBlock(x, y, z))) return float(y + 1);
    }
    return 0.0f;
}

void EntityManager::update(const EntityContext& ctx, const EntityEvents& ev, float dt) {
    if (!ctx.world) return;
    World& w = *ctx.world;
    dt = clampf(dt, 0.0f, 0.05f);
    if (dt <= 0.0f) return;
    struct PendingDrop { uint16_t item; uint16_t count; Vec3 pos; };
    std::vector<PendingDrop> pending;
    auto dropLoot = [&](uint16_t item, int count, const Vec3& pos) {
        if (item && count > 0) pending.push_back({item, uint16_t(count), pos});
    };

    for (size_t i = 0; i < entities_.size();) {
        Entity& e = entities_[i];
        e.age += dt;
        e.hurtTimer = std::max(0.0f, e.hurtTimer - dt);
        e.attackCd = std::max(0.0f, e.attackCd - dt);
        bool remove = false;
        Vec3 toPlayer = ctx.playerFeet - e.pos;
        float distP = length(toPlayer);
        float hw = entityHalfWidth(e.type), hh = entityHeight(e.type);
        bool inDome = e.hostile ? w.isInDome(e.pos + Vec3{0, hh * 0.5f, 0}, 8.0f) : false;

        // ---------------------------------------------------------------- objets au sol
        if (e.type == CR_DROP) {
            if (e.age < 0.25f) {
                // petite pause avant ramassage
                e.vel.x *= (1.0f - 6.0f * dt); e.vel.z *= (1.0f - 6.0f * dt);
            }
            e.vel.y -= 18.0f * dt;
            MoveOut m = moveBox(w, e.pos, e.vel, 0.16f, 0.32f, dt);
            e.onGround = m.onGround; e.inWater = m.inWater;
            if (m.onGround) { e.vel.x *= (1.0f - 8.0f * dt); e.vel.z *= (1.0f - 8.0f * dt); }
            if (m.inWater) e.vel.y = std::max(e.vel.y, 1.2f);
            if (e.pos.y < -10.0f || e.age > 180.0f) remove = true;
            if (remove) { e = std::move(entities_.back()); entities_.pop_back(); continue; }
            ++i; continue;
        }

        // ---------------------------------------------------------------- Trotteur
        if (e.type == CR_TROTTER) {
            float speed = 0.0f;
            float dirX = 0.0f, dirZ = 0.0f;
            if (e.fleeTimer > 0.0f) {
                e.fleeTimer -= dt;
                float l = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z);
                if (l > 0.05f) { dirX = -toPlayer.x / l; dirZ = -toPlayer.z / l; }
                else { dirX = std::cos(e.wanderAngle); dirZ = std::sin(e.wanderAngle); }
                speed = 3.2f;
                e.state = 2;
            } else {
                if (distP < 2.6f && distP > 0.01f && e.age > 1.0f) e.fleeTimer = 2.2f;
                if (e.aiTimer <= 0.0f) {
                    e.aiTimer = 1.8f + rnd01() * 3.4f;
                    e.wanderAngle = rnd01() * 6.2831853f;
                    e.state = rnd01() < 0.28f ? 3 : 0;
                }
                e.aiTimer -= dt;
                if (e.state == 0) { dirX = std::cos(e.wanderAngle); dirZ = std::sin(e.wanderAngle); speed = 1.15f; }
            }
            e.vel.x = dirX * speed; e.vel.z = dirZ * speed;
            e.vel.y -= 24.0f * dt;
            if (speed > 0.1f) e.yaw = std::atan2(-dirX, -dirZ);
            MoveOut m = moveBox(w, e.pos, e.vel, hw, hh, dt);
            e.onGround = m.onGround; e.inWater = m.inWater;
            if ((m.hitX || m.hitZ) && (e.onGround || e.inWater)) { e.vel.y = e.inWater ? 5.4f : 7.8f; if (e.state == 0) e.aiTimer = 0.0f; }
            if (m.inWater) e.vel.y = std::max(e.vel.y, 3.8f);
            if (e.onGround && speed > 0.1f) e.phase += speed * dt * 2.6f;
            else if (!e.onGround) e.phase += dt * 1.5f;
            if (distP > 84.0f || e.pos.y < -5.0f) remove = true;
        }
        // ---------------------------------------------------------------- Lièvre d'Éther & Cerf des Brumes
        else if (e.type == CR_LIEVRE || e.type == CR_CERF) {
            const bool deer = (e.type == CR_CERF);
            const float fleeSpd = deer ? 3.7f : 5.0f, walkSpd = deer ? 1.0f : 1.45f;
            const float startleR = deer ? 2.6f : 3.4f;
            float speed = 0.0f, dirX = 0.0f, dirZ = 0.0f;
            if (e.fleeTimer > 0.0f) {
                e.fleeTimer -= dt;
                float l = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z);
                if (l > 0.05f) { dirX = -toPlayer.x / l; dirZ = -toPlayer.z / l; }
                else { dirX = std::cos(e.wanderAngle); dirZ = std::sin(e.wanderAngle); }
                speed = fleeSpd; e.state = 2;
            } else {
                if (distP < startleR && distP > 0.01f && e.age > 1.2f) e.fleeTimer = deer ? 3.4f : 2.8f;
                if (e.aiTimer <= 0.0f) {
                    e.aiTimer = deer ? (2.4f + rnd01() * 3.6f) : (1.1f + rnd01() * 2.4f);
                    e.wanderAngle = rnd01() * 6.2831853f;
                    e.state = (e.id % 3u == 0u) ? 3 : 0;
                }
                e.aiTimer -= dt;
                if (e.state == 0) { dirX = std::cos(e.wanderAngle); dirZ = std::sin(e.wanderAngle); speed = walkSpd; }
            }
            e.vel.x = dirX * speed; e.vel.z = dirZ * speed;
            e.vel.y -= 24.0f * dt;
            // Le lièvre bondit par petits sauts ; le cerf trotte et saute les obstacles.
            if (e.type == CR_LIEVRE && speed > 0.1f && e.onGround && rnd01() < dt * (e.fleeTimer > 0.0f ? 5.5f : 1.9f))
                e.vel.y = e.fleeTimer > 0.0f ? 6.4f : 4.2f;
            if (speed > 0.1f) e.yaw = std::atan2(-dirX, -dirZ);
            MoveOut m = moveBox(w, e.pos, e.vel, hw, hh, dt);
            e.onGround = m.onGround; e.inWater = m.inWater;
            if ((m.hitX || m.hitZ) && (e.onGround || e.inWater)) {
                e.vel.y = e.inWater ? 5.4f : (deer ? 7.6f : 6.2f);
                if (e.state == 0) e.aiTimer = 0.0f;
            }
            if (m.inWater) e.vel.y = std::max(e.vel.y, 3.8f);
            if (e.onGround && speed > 0.1f) e.phase += speed * dt * (deer ? 1.6f : 2.8f);
            else if (!e.onGround) e.phase += dt * 1.2f;
            if (distP > 84.0f || e.pos.y < -5.0f) remove = true;
        }
        // ---------------------------------------------------------------- Papillon de Sève
        else if (e.type == CR_PAPILLON) {
            e.phase += dt * 17.0f;
            Vec3 fromHome = e.pos - e.home;
            Vec3 desired{0, 0, 0};
            if (distP < 2.2f && !ctx.playerDead) {
                Vec3 away = normalize(e.pos - ctx.playerFeet + Vec3{0, 0.6f, 0});
                desired = away * 2.6f; desired.y = 1.8f;
            } else {
                if (e.aiTimer <= 0.0f) { e.aiTimer = 0.5f + rnd01() * 1.3f; e.wanderAngle += (rnd01() - 0.5f) * 5.0f; }
                e.aiTimer -= dt;
                desired.x = std::cos(e.wanderAngle) * 1.1f + std::cos(e.age * 5.3f + float(e.id)) * 0.55f;
                desired.z = std::sin(e.wanderAngle) * 1.1f + std::sin(e.age * 4.7f + float(e.id)) * 0.55f;
                desired.y = std::sin(e.age * 6.1f + float(e.id) * 1.7f) * 0.9f;
                float hl = std::sqrt(fromHome.x * fromHome.x + fromHome.z * fromHome.z);
                if (hl > 7.0f) { desired.x -= fromHome.x / hl * 2.4f; desired.z -= fromHome.z / hl * 2.4f; }
            }
            float k = 1.0f - std::exp(-3.2f * dt);
            e.vel.x += (desired.x - e.vel.x) * k;
            e.vel.y += (desired.y - e.vel.y) * k;
            e.vel.z += (desired.z - e.vel.z) * k;
            e.pos += e.vel * dt;
            float g = groundBelow(w, e.pos, hw);
            float minY = g + 0.55f, maxY = g + 3.6f;
            if (e.pos.y < minY) { e.pos.y = minY; e.vel.y = std::fabs(e.vel.y) + 0.4f; }
            if (e.pos.y > maxY) { e.pos.y = maxY; e.vel.y = -std::fabs(e.vel.y) * 0.5f; }
            int bx = int(std::floor(e.pos.x)), by = int(std::floor(e.pos.y + 0.3f)), bz = int(std::floor(e.pos.z));
            if (blockSolid(w.getBlock(bx, by, bz))) e.vel.y = -1.0f;
            e.yaw = std::atan2(-e.vel.x, -e.vel.z);
            if (distP > 46.0f || e.pos.y < -5.0f) remove = true;
        }
        // ---------------------------------------------------------------- Lumibiche
        else if (e.type == CR_LUMIBICHE) {
            e.phase += dt * 6.5f;
            Vec3 desired{0, 0, 0};
            float horiz = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z);
            Vec3 fromHome = e.pos - e.home;
            if (toPlayer.x * toPlayer.x + (ctx.playerEye.y - (e.pos.y + 0.5f)) * (ctx.playerEye.y - (e.pos.y + 0.5f)) + toPlayer.z * toPlayer.z < 2.6f * 2.6f && !ctx.playerDead) {
                // s'éloigne doucement du joueur
                Vec3 away = normalize(e.pos + Vec3{0, 0.5f, 0} - ctx.playerEye);
                desired = away * 2.8f; desired.y += 0.8f;
            } else {
                if (e.aiTimer <= 0.0f) {
                    e.aiTimer = 1.4f + rnd01() * 2.6f;
                    e.wanderAngle += (rnd01() - 0.5f) * 3.6f;
                }
                e.aiTimer -= dt;
                float orbit = 2.1f;
                desired.x = std::cos(e.wanderAngle) * orbit;
                desired.z = std::sin(e.wanderAngle) * orbit;
                desired.y = std::sin(e.age * 2.1f + float(e.id) * 0.7f) * 0.55f;
                // rappel vers le domicile
                float hl = std::sqrt(fromHome.x * fromHome.x + fromHome.z * fromHome.z);
                if (hl > 10.0f) { desired.x -= fromHome.x / hl * 2.2f; desired.z -= fromHome.z / hl * 2.2f; }
                if (horiz > 15.0f) {
                    desired.x -= toPlayer.x / std::max(horiz, 0.01f) * 3.0f;
                    desired.z -= toPlayer.z / std::max(horiz, 0.01f) * 3.0f;
                }
            }
            float k = 1.0f - std::exp(-2.4f * dt);
            e.vel.x += (desired.x - e.vel.x) * k;
            e.vel.y += (desired.y - e.vel.y) * k;
            e.vel.z += (desired.z - e.vel.z) * k;
            e.pos += e.vel * dt;
            // altitude : rester au-dessus du sol et sous le plafond
            float g = groundBelow(w, e.pos, hw);
            float minY = g + 1.7f;
            if (e.pos.y < minY) { e.pos.y = minY; if (e.vel.y < 0) e.vel.y = 0.4f; }
            int bx = int(std::floor(e.pos.x)), by = int(std::floor(e.pos.y + hh)), bz = int(std::floor(e.pos.z));
            if (blockSolid(w.getBlock(bx, by, bz))) e.vel.y = std::min(e.vel.y, -1.2f);
            float sp = std::sqrt(e.vel.x * e.vel.x + e.vel.z * e.vel.z);
            if (sp > 0.15f) e.yaw = std::atan2(-e.vel.x, -e.vel.z);
            if (distP > 86.0f || e.pos.y < -6.0f) remove = true;
        }
        // ---------------------------------------------------------------- Rôdeur d'Ombre
        else if (e.type == CR_RODEUR) {
            float speedMul = inDome ? 0.52f : 1.0f;
            bool chasing = false;
            Vec3 eyePos{e.pos.x, e.pos.y + 1.1f, e.pos.z};
            float dist3 = length(ctx.playerEye - eyePos);
            float dirX = 0.0f, dirZ = 0.0f, speed = 0.0f;
            if (!ctx.playerCreative && !ctx.playerDead && dist3 < 21.0f && distP < 22.0f) {
                chasing = true; e.state = 1;
                float hl = std::sqrt(toPlayer.x * toPlayer.x + toPlayer.z * toPlayer.z);
                if (hl > 0.05f) { dirX = toPlayer.x / hl; dirZ = toPlayer.z / hl; }
                speed = hl > 1.15f ? 2.55f : 0.0f;
                if (dist3 < 1.95f && e.attackCd <= 0.0f) {
                    e.attackCd = 1.15f;
                    ev.hurtPlayer(3.5f, eyePos, "Rôdeur d'Ombre");
                    ev.sound(SND_MOB_RODEUR, 0.8f, 1.0f + rnd01() * 0.15f, e.pos);
                } else if (distP < 6.0f && rnd01() < dt * 0.5f) {
                    ev.sound(SND_MOB_RODEUR, 0.35f, 1.25f + rnd01() * 0.2f, e.pos);
                }
            } else {
                if (chasing) e.state = 0;
                if (e.aiTimer <= 0.0f) {
                    e.aiTimer = 2.0f + rnd01() * 3.0f;
                    e.wanderAngle = rnd01() * 6.2831853f;
                    e.state = rnd01() < 0.45f ? 3 : 0;
                }
                e.aiTimer -= dt;
                if (e.state == 0) { dirX = std::cos(e.wanderAngle); dirZ = std::sin(e.wanderAngle); speed = 0.95f; }
            }
            e.vel.x = dirX * speed * speedMul; e.vel.z = dirZ * speed * speedMul;
            e.vel.y -= 24.0f * dt;
            if (speed > 0.05f || chasing) e.yaw = std::atan2(-dirX, -dirZ);
            MoveOut m = moveBox(w, e.pos, e.vel, hw, hh, dt);
            e.onGround = m.onGround; e.inWater = m.inWater;
            if ((m.hitX || m.hitZ) && (e.onGround || e.inWater)) {
                e.vel.y = e.inWater ? 5.8f : 8.2f;
                if (!chasing) e.aiTimer = 0.0f;
            }
            if (m.inWater) e.vel.y = std::max(e.vel.y, 4.2f);
            float hspeed = std::sqrt(e.vel.x * e.vel.x + e.vel.z * e.vel.z);
            if (e.onGround && hspeed > 0.1f) e.phase += hspeed * dt * 2.5f;
            if (distP > 88.0f || e.pos.y < -5.0f) remove = true;
        }
        // ---------------------------------------------------------------- Volanciel
        else if (e.type == CR_VOLANCIEL) {
            e.phase += dt * 4.5f;
            float speedMul = inDome ? 0.55f : 1.0f;
            Vec3 center{e.pos.x, e.pos.y + 0.62f, e.pos.z};
            float dist3 = length(ctx.playerEye - center);
            Vec3 desired{0, 0, 0};
            bool chasing = !ctx.playerCreative && !ctx.playerDead && dist3 < 25.0f;
            if (chasing) {
                e.state = 1;
                if (e.fleeTimer > 0.0f) {
                    e.fleeTimer -= dt;
                    Vec3 away = normalize(Vec3{center.x - ctx.playerEye.x, 1.0f, center.z - ctx.playerEye.z});
                    desired = away * 3.0f;
                } else {
                    Vec3 dir = normalize(ctx.playerEye + Vec3{0, 0.1f, 0} - center);
                    desired = dir * 3.7f;
                    if (dist3 < 2.05f && e.attackCd <= 0.0f) {
                        e.attackCd = 1.5f;
                        e.fleeTimer = 0.85f;
                        ev.hurtPlayer(4.5f, center, "Volanciel");
                        ev.sound(SND_MOB_VOLANCIEL, 0.8f, 1.0f + rnd01() * 0.2f, center);
                    }
                }
            } else {
                e.state = 0;
                if (e.aiTimer <= 0.0f) {
                    e.aiTimer = 1.6f + rnd01() * 2.4f;
                    e.wanderAngle += (rnd01() - 0.5f) * 3.2f;
                }
                e.aiTimer -= dt;
                desired.x = std::cos(e.wanderAngle) * 1.9f;
                desired.z = std::sin(e.wanderAngle) * 1.9f;
                desired.y = std::sin(e.age * 1.6f + float(e.id)) * 0.5f;
                Vec3 fromHome = e.pos - e.home;
                float hl = std::sqrt(fromHome.x * fromHome.x + fromHome.z * fromHome.z);
                if (hl > 12.0f) { desired.x -= fromHome.x / hl * 2.4f; desired.z -= fromHome.z / hl * 2.4f; }
                if (distP > 30.0f) { desired.x -= toPlayer.x / std::max(distP, 0.01f) * 2.6f; desired.z -= toPlayer.z / std::max(distP, 0.01f) * 2.6f; }
            }
            if (speedMul < 1.0f) { desired.x *= speedMul; desired.z *= speedMul; desired.y = std::min(desired.y, 0.8f); }
            float k = 1.0f - std::exp(-2.6f * dt);
            e.vel.x += (desired.x - e.vel.x) * k;
            e.vel.y += (desired.y - e.vel.y) * k;
            e.vel.z += (desired.z - e.vel.z) * k;
            e.pos += e.vel * dt;
            float g = groundBelow(w, e.pos, hw);
            float minY = g + 2.2f;
            if (e.pos.y < minY) { e.pos.y = minY; if (e.vel.y < 0) e.vel.y = 0.6f; }
            if (e.pos.y > float(WORLD_H - 4)) { e.pos.y = float(WORLD_H - 4); e.vel.y = std::min(e.vel.y, 0.0f); }
            float hp = std::sqrt(e.vel.x * e.vel.x + e.vel.z * e.vel.z);
            if (hp > 0.2f) e.yaw = std::atan2(-e.vel.x, -e.vel.z);
            if (distP > 90.0f || e.pos.y < -5.0f) remove = true;
        }

        // ---------------------------------------------------------------- effets du dôme sur les hostiles
        if (e.hostile && !remove) {
            if (inDome) {
                e.burnTimer += dt;
                if (e.burnTimer >= 0.5f) {
                    e.burnTimer = 0.0f;
                    e.health -= 2.4f;
                    e.hurtTimer = 0.18f;
                    if (rnd01() < 0.6f) ev.sound(SND_MOB_HURT, 0.3f, 1.3f, e.pos);
                }
            } else {
                e.burnTimer = 0.0f;
            }
        }

        // ---------------------------------------------------------------- mort / butin
        if (!remove && e.health <= 0.0f) {
            Vec3 dropPos = e.pos + Vec3{0, std::min(0.7f, hh * 0.5f), 0};
            switch (e.type) {
                case CR_TROTTER:
                    dropLoot(ITEM_MEAT, 1 + (rnd01() < 0.55f ? 1 : 0), dropPos);
                    if (rnd01() < 0.45f) dropLoot(ITEM_FIBER, 1, dropPos);
                    break;
                case CR_LUMIBICHE:
                    dropLoot(ITEM_LUMEN_DUST, 1 + (rnd01() < 0.4f ? 1 : 0), dropPos);
                    break;
                case CR_RODEUR:
                    dropLoot(ITEM_SHADOW_SHARD, 1, dropPos);
                    if (rnd01() < 0.35f) dropLoot(ITEM_COAL, 1, dropPos);
                    break;
                case CR_VOLANCIEL:
                    if (rnd01() < 0.8f) dropLoot(ITEM_SHADOW_SHARD, 1 + (rnd01() < 0.3f ? 1 : 0), dropPos);
                    if (rnd01() < 0.45f) dropLoot(ITEM_LUMEN_DUST, 1, dropPos);
                    break;
                case CR_LIEVRE:
                    dropLoot(ITEM_MEAT, 1 + (rnd01() < 0.2f ? 1 : 0), dropPos);
                    if (rnd01() < 0.35f) dropLoot(ITEM_FIBER, 1, dropPos);
                    break;
                case CR_CERF:
                    dropLoot(ITEM_MEAT, 2 + (rnd01() < 0.5f ? 1 : 0), dropPos);
                    if (rnd01() < 0.6f) dropLoot(ITEM_FIBER, 1 + (rnd01() < 0.3f ? 1 : 0), dropPos);
                    break;
                case CR_PAPILLON:
                    if (rnd01() < 0.3f) dropLoot(ITEM_LUMEN_DUST, 1, dropPos);
                    break;
                default: break;
            }
            ev.sound(SND_MOB_HURT, 0.55f, e.type == CR_RODEUR ? 0.7f : 1.15f, e.pos);
            remove = true;
        }
        if (remove) { e = std::move(entities_.back()); entities_.pop_back(); continue; }
        ++i;
    }

    // Apparition des objets au sol (hors itération pour ne pas invalider les références)
    for (auto& pd : pending) {
        Vec3 vel{(rnd01() - 0.5f) * 2.2f, 2.6f + rnd01() * 1.4f, (rnd01() - 0.5f) * 2.2f};
        spawnDrop(pd.item, pd.count, pd.pos, vel);
    }

    // ---------------------------------------------------------------- apparitions périodiques
    spawnTimer_ -= dt;
    if (spawnTimer_ <= 0.0f) {
        spawnTimer_ = 1.2f + rnd01() * 1.8f;
        spawnAttempt(ctx);
    }
}

int EntityManager::spawnAttempt(const EntityContext& ctx) {
    if (!ctx.world) return 0;
    World& w = *ctx.world;
    int nPass = countPassives(), nHost = countHostiles();
    int nPap = countType(CR_PAPILLON);
    if (nPass >= 8 && nHost >= 5) return 0;
    if (entities_.size() > 48) return 0;
    float ang = rnd01() * 6.2831853f;
    float radius = 13.0f + rnd01() * 17.0f;
    int px = int(std::floor(ctx.playerFeet.x + std::cos(ang) * radius));
    int pz = int(std::floor(ctx.playerFeet.z + std::sin(ang) * radius));
    if (!w.isBlockLoaded(px, pz)) return 0;
    int gy = w.findGroundY(px, pz);
    if (gy < 1) return 0;
    uint8_t ground = w.getBlock(px, gy, pz);
    if (ground == BLOCK_AIR || blockDef(ground).liquid || ground == BLOCK_LEAVES || ground == BLOCK_LOG) return 0;
    if (ground == BLOCK_WATER) return 0;
    if (w.getBlock(px, gy + 1, pz) != BLOCK_AIR || w.getBlock(px, gy + 2, pz) != BLOCK_AIR) return 0;
    Biome biome = w.biomeAt(px, pz);
    bool night = ctx.dayFactor < 0.36f;
    Vec3 surf{px + 0.5f, gy + 1.02f, pz + 0.5f};

    // --- hostiles (nuit, hors dôme, pas en créatif) ---
    if (night && !ctx.playerCreative && nHost < 5 && rnd01() < 0.62f) {
        float pick = rnd01();
        if (pick < 0.38f) {
            Vec3 pos{px + 0.5f, gy + 1.0f + 3.2f + rnd01() * 2.5f, pz + 0.5f};
            if (!w.isInDome(pos + Vec3{0, 0.6f, 0}, 8.6f)) {
                spawnCreature(CR_VOLANCIEL, pos);
                return 1;
            }
        } else if (ground != BLOCK_SAND || biome != Biome::Ocean) {
            if (!w.isInDome(surf + Vec3{0, 0.9f, 0}, 8.6f)) {
                spawnCreature(CR_RODEUR, surf);
                return 1;
            }
        }
    }

    // --- passifs (faune propre à chaque biome) ---
    const bool grass = (ground == BLOCK_GRASS || ground == BLOCK_PODZOL || ground == BLOCK_MOSS_BLOCK);
    const bool flowerBiome = (biome == Biome::Cerisiers || biome == Biome::Jungle || biome == Biome::Plaines ||
                              biome == Biome::Savane || biome == Biome::Foret || biome == Biome::Marais);
    if (flowerBiome && nPap < 4 && rnd01() < (biome == Biome::Cerisiers ? 0.42f : 0.22f)) {
        spawnCreature(CR_PAPILLON, Vec3{px + 0.5f, gy + 1.7f + rnd01() * 0.9f, pz + 0.5f});
        return 1;
    }
    if (nPass < 8) {
        const float roll = rnd01();
        if (biome == Biome::Cerisiers || biome == Biome::Foret || biome == Biome::Taiga) {
            if (grass && roll < 0.42f && countType(CR_CERF) < 3) { spawnCreature(CR_CERF, surf); return 1; }
        }
        if (biome == Biome::Foret && rnd01() < 0.50f && countType(CR_LUMIBICHE) < 4) {
            Vec3 pos{px + 0.5f, gy + 1.0f + 2.2f + rnd01() * 2.2f, pz + 0.5f};
            spawnCreature(CR_LUMIBICHE, pos);
            return 1;
        }
        if ((biome == Biome::Plaines || biome == Biome::Savane || biome == Biome::Toundra) && (grass || ground == BLOCK_SNOW) &&
            roll < 0.55f && countType(CR_LIEVRE) < 4) {
            spawnCreature(CR_LIEVRE, surf);
            return 1;
        }
        if ((biome == Biome::Plaines || biome == Biome::Foret || biome == Biome::Savane) && ground == BLOCK_GRASS) {
            float chance = night ? 0.25f : 0.72f;
            if (rnd01() < chance && countType(CR_TROTTER) < 4) {
                spawnCreature(CR_TROTTER, surf);
                return 1;
            }
        }
        if ((biome == Biome::Marais || biome == Biome::Jungle) && rnd01() < 0.30f && countType(CR_LUMIBICHE) < 4) {
            Vec3 pos{px + 0.5f, gy + 1.0f + 2.0f + rnd01() * 1.8f, pz + 0.5f};
            spawnCreature(CR_LUMIBICHE, pos);
            return 1;
        }
    }
    return 0;
}

} // namespace aetheria

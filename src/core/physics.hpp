#pragma once
#include "world.hpp"

namespace aetheria {

struct MoveOut {
    bool hitX = false, hitY = false, hitZ = false;
    bool onGround = false;
    bool inWater = false;
    bool hitCeiling = false;
};

// Teste si une boîte (pieds au centre) touche un bloc solide.
bool boxCollides(const World& w, const Vec3& feet, float halfW, float height);
// true si la boîte recouvre le bloc solide (bx,by,bz).
bool boxOverlapsBlock(const Vec3& feet, float halfW, float height, int bx, int by, int bz);
// Déplace une boîte avec collisions par pas de 0.35 bloc et résolution par dichotomie.
MoveOut moveBox(const World& w, Vec3& feet, Vec3& vel, float halfW, float height, float dt);

} // namespace aetheria

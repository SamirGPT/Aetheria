#include "physics.hpp"
#include <algorithm>
#include <cmath>

namespace aetheria {

bool boxOverlapsBlock(const Vec3& feet, float halfW, float height, int bx, int by, int bz) {
    const float eps = 1e-4f;
    float minX = feet.x - halfW, maxX = feet.x + halfW - eps;
    float minY = feet.y, maxY = feet.y + height - eps;
    float minZ = feet.z - halfW, maxZ = feet.z + halfW - eps;
    return minX < float(bx + 1) && maxX > float(bx) && minY < float(by + 1) && maxY > float(by) && minZ < float(bz + 1) && maxZ > float(bz);
}

bool boxCollides(const World& w, const Vec3& feet, float halfW, float height) {
    const float eps = 1e-4f;
    int x0 = int(std::floor(feet.x - halfW)), x1 = int(std::floor(feet.x + halfW - eps));
    int y0 = int(std::floor(feet.y)), y1 = int(std::floor(feet.y + height - eps));
    int z0 = int(std::floor(feet.z - halfW)), z1 = int(std::floor(feet.z + halfW - eps));
    for (int y = y0; y <= y1; ++y) for (int z = z0; z <= z1; ++z) for (int x = x0; x <= x1; ++x) {
        if (!blockSolid(w.getBlock(x, y, z))) continue;
        if (boxOverlapsBlock(feet, halfW, height, x, y, z)) return true;
    }
    return false;
}

MoveOut moveBox(const World& w, Vec3& feet, Vec3& vel, float halfW, float height, float dt) {
    MoveOut out;
    auto liquidAt = [&](float fx, float fy, float fz) {
        return blockDef(w.getBlock(int(std::floor(fx)), int(std::floor(fy)), int(std::floor(fz)))).liquid;
    };
    out.inWater = liquidAt(feet.x, feet.y + 0.25f, feet.z) || liquidAt(feet.x, feet.y + 0.9f, feet.z);

    auto moveAxis = [&](int axis, float& hitFlag) {
        float delta = (axis == 0 ? vel.x : (axis == 1 ? vel.y : vel.z)) * dt;
        if (std::fabs(delta) < 1e-7f) return;
        int steps = std::max(1, int(std::ceil(std::fabs(delta) / 0.35f)));
        float step = delta / float(steps);
        for (int i = 0; i < steps; ++i) {
            Vec3 old = feet;
            if (axis == 0) feet.x += step; else if (axis == 1) feet.y += step; else feet.z += step;
            if (!boxCollides(w, feet, halfW, height)) continue;
            // dichotomie entre old (valide) et feet (invalide)
            float lo = 0.0f, hi = 1.0f;
            for (int k = 0; k < 12; ++k) {
                float mid = (lo + hi) * 0.5f;
                Vec3 test = old;
                if (axis == 0) test.x = old.x + step * mid; else if (axis == 1) test.y = old.y + step * mid; else test.z = old.z + step * mid;
                if (boxCollides(w, test, halfW, height)) hi = mid; else lo = mid;
            }
            feet = old;
            if (axis == 0) { feet.x = old.x + step * lo; hitFlag = 1; vel.x = 0; out.hitX = true; }
            else if (axis == 1) {
                feet.y = old.y + step * lo; hitFlag = 1;
                if (step < 0) out.onGround = true; else out.hitCeiling = true;
                vel.y = 0;
                out.hitY = true;
            } else { feet.z = old.z + step * lo; hitFlag = 1; vel.z = 0; out.hitZ = true; }
            return;
        }
    };
    float fy = 0;
    moveAxis(1, fy);
    if (!out.hitY) {
        // sol sous les pieds ?
        Vec3 probe = feet; probe.y -= 0.02f;
        if (vel.y <= 0.001f && boxCollides(w, probe, halfW, height)) out.onGround = true;
    }
    moveAxis(0, fy);
    moveAxis(2, fy);
    return out;
}

} // namespace aetheria

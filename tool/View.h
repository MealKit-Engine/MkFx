#pragma once

// The camera of the preview: an orbit around a point a little above the effect
#include "mkfx/Sim.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace mkfx::tool {

inline constexpr float kPi = 3.14159265f;
inline constexpr float kFov = 50.0f * kPi / 180.0f;
inline constexpr Vec3 kTarget{0.0f, 0.6f, 0.0f};

struct View {
    Vec3 eye, right, up, forward;
    float focal = 1.0f;
    ImVec2 center;
    bool project(Vec3 p, ImVec2& out, float& depth) const {
        const Vec3 d{p.x - eye.x, p.y - eye.y, p.z - eye.z};
        depth = d.x * forward.x + d.y * forward.y + d.z * forward.z;
        if (depth < 0.05f) return false;
        const float x = d.x * right.x + d.y * right.y + d.z * right.z, y = d.x * up.x + d.y * up.y + d.z * up.z;
        out = ImVec2(center.x + x * focal / depth, center.y - y * focal / depth);
        return true;
    }
    // The point at this depth under a point of the screen
    Vec3 under(ImVec2 screen, float depth) const {
        const float x = (screen.x - center.x) / focal * depth, y = (center.y - screen.y) / focal * depth;
        return {eye.x + forward.x * depth + right.x * x + up.x * y, eye.y + forward.y * depth + right.y * x + up.y * y, eye.z + forward.z * depth + right.z * x + up.z * y};
    }
};

inline View makeView(float yaw, float pitch, float distance, ImVec2 a, ImVec2 b, Vec3 target = kTarget) {
    View v;
    const float cp = std::cos(pitch);
    v.eye = Vec3{target.x + distance * cp * std::sin(yaw), target.y + distance * std::sin(pitch), target.z + distance * cp * std::cos(yaw)};
    const Vec3 f{target.x - v.eye.x, target.y - v.eye.y, target.z - v.eye.z};
    const float fl = std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z);
    v.forward = Vec3{f.x / fl, f.y / fl, f.z / fl};
    const Vec3 r{v.forward.z, 0.0f, -v.forward.x}; // world up x forward: x to the right when z goes away, as in the game
    const float rl = std::max(1e-4f, std::sqrt(r.x * r.x + r.z * r.z));
    v.right = Vec3{r.x / rl, 0.0f, r.z / rl};
    v.up = Vec3{v.forward.y * v.right.z - v.forward.z * v.right.y, v.forward.z * v.right.x - v.forward.x * v.right.z,
                v.forward.x * v.right.y - v.forward.y * v.right.x};
    v.center = ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
    v.focal = (b.y - a.y) * 0.5f / std::tan(kFov * 0.5f);
    return v;
}

// The ground is all there is of a world for particles that collide with it
inline bool meetGround(float ground, Vec3 from, Vec3 to, Hit& hit) {
    if (from.y < ground || to.y >= ground) return false;
    const float t = from.y > to.y ? (from.y - ground) / (from.y - to.y) : 0.0f;
    hit = {{from.x + (to.x - from.x) * t, ground, from.z + (to.z - from.z) * t}, {0.0f, 1.0f, 0.0f}};
    return true;
}

} // namespace mkfx::tool

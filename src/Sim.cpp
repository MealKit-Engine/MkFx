#include "mkfx/Sim.h"

#include <algorithm>
#include <cmath>

namespace mkfx {
namespace {

constexpr float kTwoPi = 6.28318530718f;

Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length(Vec3 a) { return std::sqrt(dot(a, a)); }
Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (Vec3{b.x - a.x, b.y - a.y, b.z - a.z}) * t; }

} // namespace

Pcg32::Pcg32(uint64_t seed, uint64_t sequence) {
    inc = (sequence << 1u) | 1u;
    next();
    state += seed;
    next();
}

uint32_t Pcg32::next() {
    const uint64_t old = state;
    state = old * 6364136223846793005ull + inc;
    const uint32_t xorShifted = static_cast<uint32_t>(((old >> 18u) ^ old) >> 27u);
    const uint32_t rot = static_cast<uint32_t>(old >> 59u);
    return (xorShifted >> rot) | (xorShifted << ((32u - rot) & 31u));
}

uint32_t mixColor(Color a, Color b, float t) {
    auto ch = [&](uint32_t shift) {
        const float x = static_cast<float>((a.value >> shift) & 0xFF), y = static_cast<float>((b.value >> shift) & 0xFF);
        return static_cast<uint32_t>(x + (y - x) * t + 0.5f) << shift;
    };
    return ch(0) | ch(8) | ch(16) | ch(24);
}

float sizeOverLife(const Effect& fx, float life) {
    SizeKey from{0.0f, fx.sizeStart}, to{1.0f, fx.sizeEnd};
    for (const SizeKey& key : fx.sizeKeys) {
        if (life < key.at) {
            to = key;
            break;
        }
        from = key;
    }
    return from.size + (to.size - from.size) * ((life - from.at) / (to.at - from.at));
}

Color colorOverLife(const Effect& fx, float life) {
    ColorKey from{0.0f, fx.colorStart}, to{1.0f, fx.colorEnd};
    for (const ColorKey& key : fx.colorKeys) {
        if (life < key.at) {
            to = key;
            break;
        }
        from = key;
    }
    return Color{mixColor(from.color, to.color, (life - from.at) / (to.at - from.at))};
}

void Emitter::spawn(const Effect& fx, Vec3 position, float strength) {
    const uint32_t count = static_cast<uint32_t>(static_cast<float>(fx.count) * std::clamp(strength, 0.0f, 1.0f) + 0.5f);
    const float len = length(fx.direction);
    const Vec3 dir = len > 1e-4f ? fx.direction * (1.0f / len) : Vec3{0, 1, 0};
    for (uint32_t i = 0; i < count && m_sparks.size() < kMaxParticles; ++i) {
        Vec3 ball;
        do {
            ball = Vec3{m_rng.range(-1, 1), m_rng.range(-1, 1), m_rng.range(-1, 1)};
        } while (dot(ball, ball) > 1.0f);
        const float bl = length(ball);
        const Vec3 random = bl > 1e-4f ? ball * (1.0f / bl) : dir;
        Vec3 v = lerp(dir, random, std::clamp(fx.spread, 0.0f, 1.0f));
        const float vl = length(v);
        v = vl > 1e-4f ? v * (1.0f / vl) : random;
        Spark s;
        s.position = position + ball * fx.radius;
        s.velocity = v * (fx.speed * (1.0f - std::clamp(fx.speedRandom, 0.0f, 1.0f) * m_rng.next01()));
        s.lifetime = std::max(0.01f, fx.lifetime * (1.0f - std::clamp(fx.lifetimeRandom, 0.0f, 1.0f) * m_rng.next01()));
        s.rotation = m_rng.range(0.0f, kTwoPi);
        s.spin = fx.spin * kTwoPi * ((m_rng.next() & 1) ? 1.0f : -1.0f);
        m_sparks.push_back(s);
    }
}

void Emitter::step(const Effect& fx, float dt) {
    for (Spark& s : m_sparks) {
        s.age += dt;
        s.velocity.y -= fx.gravity * dt;
        s.velocity = s.velocity * std::max(0.0f, 1.0f - fx.drag * dt);
        s.position = s.position + s.velocity * dt;
        s.rotation += s.spin * dt;
    }
    std::erase_if(m_sparks, [](const Spark& s) { return s.age >= s.lifetime; });
}

void Emitter::draw(const Effect& fx, std::vector<Drawn>& out) const {
    for (const Spark& s : m_sparks) {
        const float t = std::clamp(s.age / s.lifetime, 0.0f, 1.0f);
        Drawn d;
        d.position = s.position;
        d.size = sizeOverLife(fx, t);
        d.color = colorOverLife(fx, t);
        d.rotation = s.rotation;
        d.softness = fx.softness;
        d.additive = fx.additive;
        out.push_back(d);
    }
}

Cost measureCost(const Effect& fx) {
    constexpr float kStep = 1.0f / 60.0f;
    constexpr int kMaxSteps = 60 * 60; // a minute: a longer life has long been past its peak
    const float height = 2.0f * kCostDistance * std::tan(3.14159265f / 6.0f), screen = height * height * 16.0f / 9.0f;
    Cost cost;
    Emitter emitter;
    std::vector<Drawn> drawn;
    emitter.spawn(fx, {});
    for (int i = 0; i < kMaxSteps && !emitter.sparks().empty(); ++i) {
        drawn.clear();
        emitter.draw(fx, drawn);
        float area = 0.0f;
        for (const Drawn& d : drawn) area += std::min(d.size * d.size, screen); // the renderer draws the whole square
        if (area / screen > cost.screens) cost.screens = area / screen, cost.worstAt = static_cast<float>(i) * kStep;
        cost.particles = std::max(cost.particles, static_cast<uint32_t>(drawn.size()));
        emitter.step(fx, kStep);
        cost.seconds = static_cast<float>(i + 1) * kStep;
    }
    return cost;
}

} // namespace mkfx

#include "mkfx/Sim.h"

#include <algorithm>
#include <cmath>

namespace mkfx {
namespace {

constexpr float kTwoPi = 6.28318530718f;
enum Mix : uint32_t { kMixSize = 1, kMixColor, kMixGravity, kMixDrag, kMixSpin }; // particleMix's `what`

Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float length(Vec3 a) { return std::sqrt(dot(a, a)); }
Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (Vec3{b.x - a.x, b.y - a.y, b.z - a.z}) * t; }

// A curve's value for one particle; the mix is worked out only when there are two curves
template <class V>
V valueOf(const Track<V>& track, const Particle& p, float life, uint32_t what) {
    return sample(track, life, track.random() ? particleMix(p.seed, what) : 0.0f);
}

bool hasRandomTracks(const Emitter& e) { return e.gravity.random() || e.drag.random() || e.size.random() || e.color.random() || e.spin.random(); }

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

float particleMix(uint32_t seed, uint32_t what) { // murmur3's finalizer
    uint32_t h = seed ^ (what * 0x9E3779B9u);
    h = (h ^ (h >> 16)) * 0x85EBCA6Bu;
    h = (h ^ (h >> 13)) * 0xC2B2AE35u;
    h ^= h >> 16;
    return static_cast<float>(h >> 8) * (1.0f / 16777216.0f);
}

uint32_t Simulation::add(const Effect& effect) {
    m_effects.emplace_back();
    const uint32_t index = static_cast<uint32_t>(m_effects.size() - 1);
    set(index, effect);
    return index;
}

void Simulation::set(uint32_t index, const Effect& value) {
    Slot& slot = m_effects[index];
    const size_t before = slot.emitters.size();
    slot.value = value;
    slot.emitters.clear();
    for (const Emitter& e : value.emitters) slot.emitters.push_back(resolved(e, value.params));
    if (slot.emitters.size() >= before) return;
    // Particles of an emitter that is gone go too
    std::erase_if(m_particles, [&](const Particle& p) {
        Instance& instance = m_instances[p.instance];
        const bool gone = instance.effect == index && p.emitter >= slot.emitters.size();
        if (gone) --instance.alive;
        return gone;
    });
    for (uint32_t i = 0; i < m_instances.size(); ++i) release(i);
}

void Simulation::release(uint32_t index) {
    Instance& instance = m_instances[index];
    if (!instance.used || instance.emitting || instance.alive) return;
    instance.used = false;
    m_free.push_back(index);
    --m_live;
}

void Simulation::spawn(uint32_t effect, Vec3 position, float strength) {
    uint32_t index = static_cast<uint32_t>(m_instances.size());
    if (m_free.empty()) m_instances.emplace_back();
    else index = m_free.back(), m_free.pop_back();
    Instance& instance = m_instances[index];
    instance = {};
    instance.effect = effect;
    instance.position = position;
    instance.strength = std::clamp(strength, 0.0f, 1.0f);
    instance.play = m_plays++;
    instance.used = instance.emitting = true;
    ++m_live;
    emission(index, 0.0f, 0.0f, true);
    sortParticles();
    release(index);
}

void Simulation::sortParticles() {
    if (!m_unsorted) return;
    std::stable_sort(m_particles.begin(), m_particles.end(), [](const Particle& a, const Particle& b) { return a.order < b.order; });
    m_unsorted = false;
}

// What an instance emits between two of its times
void Simulation::emission(uint32_t index, float from, float to, bool first) {
    const std::vector<Emitter>& emitters = m_effects[m_instances[index].effect].emitters;
    bool waiting = false;
    for (uint32_t i = 0; i < emitters.size(); ++i) {
        const Emitter& e = emitters[i];
        const float at = std::max(e.delay, 0.0f);
        if (at > to) waiting = true;
        else if (first || at > from) emit(index, i, static_cast<uint32_t>(static_cast<float>(e.count) * m_instances[index].strength + 0.5f), to - at);
    }
    m_instances[index].emitting = waiting;
}

// late: seconds between the moment the particles are due and now, so that a delay doesn't depend on the frame rate
void Simulation::emit(uint32_t index, uint32_t emitter, uint32_t count, float late) {
    Instance& instance = m_instances[index];
    const Emitter& e = m_effects[instance.effect].emitters[emitter];
    const bool seeded = hasRandomTracks(e);
    const float len = length(e.direction);
    const Vec3 dir = len > 1e-4f ? e.direction * (1.0f / len) : Vec3{0, 1, 0};
    for (uint32_t i = 0; i < count && m_particles.size() < kMaxParticles; ++i) {
        // Uniform point in a sphere (rejection sampling) and direction: mixes the main direction and a random direction by spread
        Vec3 ball;
        do {
            ball = Vec3{m_rng.range(-1, 1), m_rng.range(-1, 1), m_rng.range(-1, 1)};
        } while (dot(ball, ball) > 1.0f);
        const float bl = length(ball);
        const Vec3 random = bl > 1e-4f ? ball * (1.0f / bl) : dir;
        Vec3 v = lerp(dir, random, std::clamp(e.spread, 0.0f, 1.0f));
        const float vl = length(v);
        v = vl > 1e-4f ? v * (1.0f / vl) : random;
        Particle p;
        p.position = instance.position + ball * e.radius;
        p.velocity = v * (e.speed * (1.0f - std::clamp(e.speedRandom, 0.0f, 1.0f) * m_rng.next01()));
        p.lifetime = std::max(0.01f, e.lifetime * (1.0f - std::clamp(e.lifetimeRandom, 0.0f, 1.0f) * m_rng.next01()));
        p.rotation = m_rng.range(0.0f, kTwoPi);
        p.turn = (m_rng.next() & 1) ? 1.0f : -1.0f;
        if (seeded) p.seed = m_rng.next(); // only then: an effect without "a | b" keeps the numbers it had in format 1
        p.instance = index;
        p.emitter = emitter;
        p.order = (static_cast<uint64_t>(instance.play) << 32) | emitter;
        if (late > 0.0f) move(p, e, late);
        if (p.age >= p.lifetime) continue;
        m_unsorted |= !m_particles.empty() && p.order < m_particles.back().order;
        m_particles.push_back(p);
        ++instance.alive;
    }
}

void Simulation::move(Particle& p, const Emitter& e, float dt) {
    p.age += dt;
    const float life = std::min(p.age / p.lifetime, 1.0f);
    p.velocity.y -= valueOf(e.gravity, p, life, kMixGravity) * dt;
    p.velocity = p.velocity * std::max(0.0f, 1.0f - valueOf(e.drag, p, life, kMixDrag) * dt);
    p.position = p.position + p.velocity * dt;
    p.rotation += valueOf(e.spin, p, life, kMixSpin) * kTwoPi * p.turn * dt;
}

void Simulation::step(float dt) {
    for (Particle& p : m_particles) move(p, m_effects[m_instances[p.instance].effect].emitters[p.emitter], dt);
    std::erase_if(m_particles, [this](const Particle& p) {
        const bool over = p.age >= p.lifetime;
        if (over) --m_instances[p.instance].alive;
        return over;
    });
    for (uint32_t i = 0; i < m_instances.size() && m_live; ++i) {
        Instance& instance = m_instances[i];
        if (!instance.used) continue;
        const float from = instance.time;
        instance.time += dt;
        if (instance.emitting) emission(i, from, instance.time, false);
        release(i);
    }
    sortParticles();
}

void Simulation::draw(std::vector<Drawn>& out) const {
    out.reserve(out.size() + m_particles.size());
    for (const Particle& p : m_particles) {
        const Emitter& e = m_effects[m_instances[p.instance].effect].emitters[p.emitter];
        const float life = std::clamp(p.age / p.lifetime, 0.0f, 1.0f);
        Drawn d;
        d.position = p.position;
        d.size = valueOf(e.size, p, life, kMixSize);
        d.color = valueOf(e.color, p, life, kMixColor);
        d.rotation = p.rotation;
        d.softness = e.softness;
        d.softDepth = e.softDepth;
        d.blend = e.blend;
        out.push_back(d);
    }
}

void Simulation::clear() {
    m_particles.clear();
    m_instances.clear();
    m_free.clear();
    m_live = 0;
}

float playLength(const Effect& effect) {
    float longest = 0.01f;
    for (const Emitter& e : effect.emitters) {
        const Emitter r = resolved(e, effect.params);
        longest = std::max(longest, std::max(r.delay, 0.0f) + std::max(r.lifetime, 0.01f));
    }
    return longest;
}

Cost measureCost(const Effect& effect) {
    constexpr float kStep = 1.0f / 60.0f;
    constexpr int kMaxSteps = 60 * 60; // a minute: a longer life has long been past its peak
    const float height = 2.0f * kCostDistance * std::tan(3.14159265f / 6.0f), screen = height * height * 16.0f / 9.0f;
    Cost cost;
    Simulation sim;
    std::vector<Drawn> drawn;
    sim.spawn(sim.add(effect), {});
    for (int i = 0; i < kMaxSteps && !sim.idle(); ++i) {
        drawn.clear();
        sim.draw(drawn);
        float area = 0.0f;
        for (const Drawn& d : drawn) area += std::min(d.size * d.size, screen); // the renderer draws the whole square
        if (area / screen > cost.screens) cost.screens = area / screen, cost.worstAt = static_cast<float>(i) * kStep;
        cost.particles = std::max(cost.particles, static_cast<uint32_t>(drawn.size()));
        sim.step(kStep);
        cost.seconds = static_cast<float>(i + 1) * kStep;
    }
    return cost;
}

} // namespace mkfx

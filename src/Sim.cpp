#include "mkfx/Sim.h"

#include <algorithm>
#include <cmath>

namespace mkfx {
namespace {

constexpr float kTwoPi = 6.28318530718f;
enum Mix : uint32_t { kMixSize = 1, kMixColor, kMixGravity, kMixDrag, kMixSpin }; // particleMix's `what`

Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Quat conjugate(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
bool turned(Quat q) { return !(q == Quat{}); }
float length(Vec3 a) { return std::sqrt(dot(a, a)); }
Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (Vec3{b.x - a.x, b.y - a.y, b.z - a.z}) * t; }

// A curve's value for one particle; the mix is worked out only when there are two curves
template <class V>
V valueOf(const Track<V>& track, const Particle& p, float life, uint32_t what) {
    return sample(track, life, track.random() ? particleMix(p.seed, what) : 0.0f);
}

constexpr float kMaxLateStep = 1.0f / 30.0f; // a particle due longer ago than kLongLate moves up to now in steps of this
constexpr float kLongLate = 0.1f;
constexpr float kRestSpeed = 0.15f;          // m/s into a surface: slower, and a particle lies still on it instead of bouncing

Vec3 directionOf(const Emitter& e) {
    const float len = length(e.direction);
    return len > 1e-4f ? e.direction * (1.0f / len) : Vec3{0, 1, 0};
}

// Two axes across a direction
void across(Vec3 dir, Vec3& u, Vec3& v) {
    u = cross(std::fabs(dir.y) > 0.99f ? Vec3{1, 0, 0} : Vec3{0, 1, 0}, dir);
    u = u * (1.0f / length(u));
    v = cross(dir, u);
}

// Value noise from a hash of the lattice, -1..1
float lattice(int32_t x, int32_t y, int32_t z, uint32_t what) {
    const uint32_t h = static_cast<uint32_t>(x) * 0x8DA6B343u ^ static_cast<uint32_t>(y) * 0xD8163841u ^ static_cast<uint32_t>(z) * 0xCB1AB31Fu;
    return particleMix(h, what) * 2.0f - 1.0f;
}

// The curl of three value noises: a push that swirls and never gathers particles in one place
Vec3 curlNoise(Vec3 p) {
    const Vec3 f{std::floor(p.x), std::floor(p.y), std::floor(p.z)};
    const Vec3 t = p - f;
    const auto cell = [](float v) { return static_cast<int32_t>(std::clamp(v, -1.0e9f, 1.0e9f)); };
    const int32_t ix = cell(f.x), iy = cell(f.y), iz = cell(f.z);
    const auto fade = [](float a) { return a * a * (3.0f - 2.0f * a); };
    const auto slope = [](float a) { return 6.0f * a * (1.0f - a); };
    const float x = fade(t.x), y = fade(t.y), z = fade(t.z), dx = slope(t.x), dy = slope(t.y), dz = slope(t.z);
    Vec3 gradient[3];
    for (uint32_t n = 0; n < 3; ++n) {
        float c[8];
        for (int32_t i = 0; i < 8; ++i) c[i] = lattice(ix + (i & 1), iy + ((i >> 1) & 1), iz + (i >> 2), n + 11u);
        const auto mix = [](float a, float b, float k) { return a + (b - a) * k; };
        const float x00 = mix(c[0], c[1], x), x10 = mix(c[2], c[3], x), x01 = mix(c[4], c[5], x), x11 = mix(c[6], c[7], x);
        gradient[n].x = dx * mix(mix(c[1] - c[0], c[3] - c[2], y), mix(c[5] - c[4], c[7] - c[6], y), z);
        gradient[n].y = dy * mix(x10 - x00, x11 - x01, z);
        gradient[n].z = dz * (mix(x01, x11, y) - mix(x00, x10, y));
    }
    return {gradient[2].y - gradient[1].z, gradient[0].z - gradient[2].x, gradient[1].x - gradient[0].y};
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

void shapeAxes(const Emitter& emitter, Vec3& direction, Vec3& u, Vec3& v) {
    direction = directionOf(emitter);
    across(direction, u, v);
}

Vec3 rotate(Quat q, Vec3 v) {
    const Vec3 u{q.x, q.y, q.z}, t = cross(u, v) * 2.0f;
    return v + t * q.w + cross(u, t);
}

uint32_t Simulation::add(const Effect& effect) {
    m_effects.emplace_back();
    const uint32_t index = static_cast<uint32_t>(m_effects.size() - 1);
    set(index, effect);
    return index;
}

void Simulation::set(uint32_t index, const Effect& value) {
    Slot& slot = m_effects[index];
    const size_t before = slot.emitters.size(), count = value.emitters.size();
    slot.value = value;
    slot.emitters.clear();
    for (const Emitter& e : value.emitters) slot.emitters.push_back(resolved(e, value.params));
    slot.played.assign(count, 0);
    for (auto& of : slot.children) of.assign(count, {});
    for (size_t i = 0; i < count; ++i) {
        const int source = sourceOf(value, i);
        if (source >= 0) slot.children[static_cast<size_t>(value.emitters[i].when)][static_cast<size_t>(source)].push_back(static_cast<uint32_t>(i));
        else slot.played[i] = value.emitters[i].from.empty();
    }
    for (Instance& instance : m_instances) {
        if (!instance.used || instance.effect != index) continue;
        instance.rateDebt.resize(count);
        instance.distanceDebt.resize(count);
        if (!instance.params.empty()) { // its own values stay, by name
            std::vector<Param> params = value.params;
            for (Param& p : params)
                for (const Param& own : instance.params)
                    if (own.name == p.name && own.isColor == p.isColor) p.value = own.value, p.color = own.color;
            instance.params = std::move(params);
            resolveParams(instance);
        }
        instance.emitting |= instance.held && loops(value); // made to loop while it plays (stop() ends the holding)
    }
    if (count >= before) return;
    // Particles of an emitter that is gone go too
    std::erase_if(m_events, [&](const Event& event) {
        Instance& instance = m_instances[event.instance];
        const bool lost = instance.effect == index && event.emitter >= count;
        if (lost) --instance.alive;
        return lost;
    });
    std::erase_if(m_particles, [&](const Particle& p) {
        const bool lost = m_instances[p.instance].effect == index && p.emitter >= count;
        if (lost) gone(p);
        return lost;
    });
    m_sorted = m_particles.size();
    for (uint32_t i = 0; i < m_instances.size(); ++i) release(i);
}

void Simulation::resolveParams(Instance& instance) {
    instance.emitters.clear();
    for (const Emitter& e : m_effects[instance.effect].value.emitters) instance.emitters.push_back(resolved(e, instance.params));
}

void Simulation::gone(const Particle& p) {
    Instance& instance = m_instances[p.instance];
    --instance.alive;
    --m_effects[instance.effect].alive;
}

void Simulation::release(uint32_t index) {
    Instance& instance = m_instances[index];
    if (!instance.used || instance.emitting || instance.alive) return;
    instance.used = false;
    m_free.push_back(index);
    --m_live;
}

// ---------------------------------------------------------------- Playing and holding

uint32_t Simulation::open(uint32_t effect, Vec3 position, Quat rotation, float strength, bool held) {
    uint32_t index = static_cast<uint32_t>(m_instances.size());
    if (m_free.empty()) m_instances.emplace_back();
    else index = m_free.back(), m_free.pop_back();
    Instance& instance = m_instances[index];
    instance = {};
    instance.effect = effect;
    instance.position = instance.before = position;
    instance.rotation = rotation;
    instance.strength = std::clamp(strength, 0.0f, 1.0f);
    instance.play = m_plays++;
    instance.used = instance.emitting = true;
    instance.held = held;
    instance.rateDebt.resize(m_effects[effect].emitters.size());
    instance.distanceDebt.resize(m_effects[effect].emitters.size());
    ++m_live;
    emission(index, 0.0f, true);
    runEvents(0.0f);
    sortParticles();
    return index;
}

void Simulation::spawn(uint32_t effect, Vec3 position, float strength) { release(open(effect, position, {}, strength, false)); }

Handle Simulation::play(uint32_t effect, Vec3 position, Quat rotation, float strength) {
    const uint32_t index = open(effect, position, rotation, strength, true);
    const Handle handle{index, m_instances[index].play + 1};
    release(index);
    return handle;
}

const Simulation::Instance* Simulation::find(Handle handle) const {
    if (!handle || handle.index >= m_instances.size()) return nullptr;
    const Instance& instance = m_instances[handle.index];
    return instance.used && instance.play + 1 == handle.id ? &instance : nullptr;
}
Simulation::Instance* Simulation::find(Handle handle) { return const_cast<Instance*>(static_cast<const Simulation*>(this)->find(handle)); }

void Simulation::move(Handle handle, Vec3 position) {
    if (Instance* instance = find(handle)) instance->position = position;
}

void Simulation::move(Handle handle, Vec3 position, Quat rotation) {
    if (Instance* instance = find(handle)) instance->position = position, instance->rotation = rotation;
}

void Simulation::place(Handle handle, Vec3 position, Quat rotation) {
    if (Instance* instance = find(handle)) instance->position = instance->before = position, instance->rotation = rotation;
}

void Simulation::setStrength(Handle handle, float strength) {
    if (Instance* instance = find(handle)) instance->strength = std::clamp(strength, 0.0f, 1.0f);
}

bool Simulation::setParam(Handle handle, std::string_view name, float value) {
    Instance* instance = find(handle);
    if (!instance) return false;
    const Param* known = findParam(m_effects[instance->effect].value, name);
    if (!known || known->isColor) return false;
    if (instance->params.empty()) instance->params = m_effects[instance->effect].value.params;
    for (Param& p : instance->params)
        if (p.name == name) {
            if (p.value == value && !instance->emitters.empty()) return true;
            p.value = value;
        }
    resolveParams(*instance);
    return true;
}

bool Simulation::setParam(Handle handle, std::string_view name, Color value) {
    Instance* instance = find(handle);
    if (!instance) return false;
    const Param* known = findParam(m_effects[instance->effect].value, name);
    if (!known || !known->isColor) return false;
    if (instance->params.empty()) instance->params = m_effects[instance->effect].value.params;
    for (Param& p : instance->params)
        if (p.name == name) {
            if (p.color == value && !instance->emitters.empty()) return true;
            p.color = value;
        }
    resolveParams(*instance);
    return true;
}

void Simulation::stop(Handle handle) {
    Instance* instance = find(handle);
    if (!instance) return;
    instance->emitting = false;
    instance->held = false; // an edit of the effect doesn't start it again
    release(handle.index);
}

void Simulation::remove(Handle handle) {
    Instance* instance = find(handle);
    if (!instance) return;
    std::erase_if(m_events, [&](const Event& event) { return event.instance == handle.index; });
    std::erase_if(m_particles, [&](const Particle& p) {
        if (p.instance != handle.index) return false;
        --m_effects[instance->effect].alive;
        return true;
    });
    m_sorted = m_particles.size();
    instance->alive = 0;
    instance->emitting = false;
    release(handle.index);
}

// ---------------------------------------------------------------- Emission

float Simulation::share(const Instance& instance) const {
    float share = instance.strength * m_quality;
    const Effect& effect = m_effects[instance.effect].value;
    if (m_hasEye && effect.reachNone > 0.0f) {
        const float far = length(instance.position - m_eye);
        if (far >= effect.reachNone) return 0.0f;
        if (far > effect.reachFull) share *= (effect.reachNone - far) / (effect.reachNone - effect.reachFull);
    }
    return share;
}

uint32_t Simulation::scaled(uint32_t count, const Instance& instance) const {
    return static_cast<uint32_t>(static_cast<float>(count) * share(instance) + 0.5f);
}

Simulation::Origin Simulation::originOf(const Instance& instance, float along) const {
    return {along >= 1.0f ? instance.position : lerp(instance.before, instance.position, along), instance.rotation, instance.velocity};
}

void Simulation::sortParticles() {
    if (m_sorted == m_particles.size()) return;
    const auto before = [](const Particle& a, const Particle& b) { return a.order < b.order; };
    const auto born = m_particles.begin() + static_cast<std::ptrdiff_t>(m_sorted);
    std::stable_sort(born, m_particles.end(), before);
    if (m_sorted && before(*born, *(born - 1))) std::inplace_merge(m_particles.begin(), born, m_particles.end(), before);
    m_sorted = m_particles.size();
}

// What an instance emits in the last dt seconds of its time. first: at its very start
void Simulation::emission(uint32_t index, float dt, bool first) {
    const size_t emitters = m_effects[m_instances[index].effect].emitters.size();
    bool waiting = false;
    for (uint32_t i = 0; i < emitters; ++i) {
        if (!m_effects[m_instances[index].effect].played[i]) continue;
        const Emitter e = emittersOf(m_instances[index])[i]; // a copy: emit may add instances' particles, never emitters, but keeps this simple
        const Instance& instance = m_instances[index];
        const float amount = share(instance);
        // The emitter's own clock. A prewarmed one is ahead, and its first call catches up
        const double ahead = std::clamp(static_cast<double>(e.prewarm), 0.0, static_cast<double>(kMaxPrewarm)) - std::max(static_cast<double>(e.delay), 0.0);
        const double to = instance.time + ahead, from = first ? std::min(to, 0.0) : to - dt;
        const bool runs = e.rate > 0.0f || e.distance > 0.0f || !e.bursts.empty() || e.loop == Loop::Yes;
        const double round = std::max(static_cast<double>(e.duration), 0.01);
        const bool loop = e.loop == Loop::Yes && instance.held;
        const double end = loop ? 1e30 : runs ? round : 0.0;
        waiting |= loop || to < end || (end == 0.0 && to < 0.0);
        if (to < 0.0 || from > end) continue;
        const auto due = [&](double at) { return (at > from || (first && at >= from)) && at <= to; };
        const auto along = [&](double at) { return dt > 0.0f ? std::clamp(1.0f - static_cast<float>(to - at) / dt, 0.0f, 1.0f) : 1.0f; };
        const auto batch = [&](double at, uint32_t count) {
            if (count && due(at)) emit(index, i, count, static_cast<float>(to - at), originOf(m_instances[index], along(at)));
        };
        const uint32_t startCount = static_cast<uint32_t>(static_cast<float>(e.count) * amount + 0.5f);
        for (double begin = loop ? std::floor(std::max(from, 0.0) / round) * round : 0.0; begin <= to; begin += round) {
            batch(begin, startCount);
            for (const Burst& burst : e.bursts)
                if (burst.at <= e.duration) batch(begin + static_cast<double>(burst.at), static_cast<uint32_t>(static_cast<float>(burst.count) * amount + 0.5f));
            if (!loop) break;
        }
        const double t0 = std::max(from, 0.0), t1 = std::min(to, end);
        if (t1 <= t0) continue;
        if (e.rate > 0.0f) {
            const double perSecond = static_cast<double>(e.rate) * static_cast<double>(amount);
            double& debt = m_instances[index].rateDebt[i];
            const double begin = debt;
            debt += perSecond * (t1 - t0);
            const uint32_t count = static_cast<uint32_t>(std::min(debt + 1e-4, static_cast<double>(kMaxParticles)));
            debt = std::max(debt - count, 0.0);
            if (debt > 1.0) debt = 0.0; // more than ever fit
            for (uint32_t k = 0; k < count; ++k) {
                const double at = std::min(t0 + (static_cast<double>(k) + 1.0 - begin) / perSecond, t1);
                emit(index, i, 1, static_cast<float>(to - at), originOf(m_instances[index], along(at)));
            }
        }
        const float moved = length(m_instances[index].position - m_instances[index].before);
        if (e.distance > 0.0f && moved > 0.0f && !first) {
            const double perMeter = static_cast<double>(e.distance) * static_cast<double>(amount);
            double& debt = m_instances[index].distanceDebt[i];
            const double begin = debt;
            debt += perMeter * static_cast<double>(moved);
            const uint32_t count = static_cast<uint32_t>(std::min(debt + 1e-4, static_cast<double>(kMaxParticles)));
            debt = std::max(debt - count, 0.0);
            if (debt > 1.0) debt = 0.0;
            for (uint32_t k = 0; k < count; ++k) {
                const float at = std::clamp(static_cast<float>((static_cast<double>(k) + 1.0 - begin) / (perMeter * static_cast<double>(moved))), 0.0f, 1.0f);
                emit(index, i, 1, dt * (1.0f - at), originOf(m_instances[index], at));
            }
        }
    }
    m_instances[index].emitting = waiting;
}

// How many of `count` new particles of an instance fit: its effect's cap, then the room for all, made by taking the ones of lower priorities
uint32_t Simulation::room(uint32_t index, uint32_t count) {
    const Slot& slot = m_effects[m_instances[index].effect];
    if (slot.value.cap) {
        const uint32_t fits = slot.alive < slot.value.cap ? std::min(count, slot.value.cap - slot.alive) : 0;
        m_dropped.capped += count - fits;
        count = fits;
    }
    size_t free = kMaxParticles - m_particles.size();
    if (count <= free) return count;
    const auto priorityOf = [&](const Particle& p) { return m_effects[m_instances[p.instance].effect].value.priority; };
    while (count > free) { // the lowest priority first, in it the oldest plays
        int32_t lowest = slot.value.priority;
        for (const Particle& p : m_particles) lowest = std::min(lowest, priorityOf(p));
        if (lowest >= slot.value.priority) break;
        size_t take = count - free, place = 0, sortedGone = 0;
        std::erase_if(m_particles, [&](const Particle& p) {
            const bool goes = take && priorityOf(p) == lowest;
            sortedGone += goes && place < m_sorted;
            ++place;
            if (!goes) return false;
            --take;
            gone(p);
            ++m_dropped.full;
            return true;
        });
        m_sorted -= sortedGone;
        free = kMaxParticles - m_particles.size();
    }
    const uint32_t fits = static_cast<uint32_t>(std::min<size_t>(count, free));
    m_dropped.full += count - fits;
    return fits;
}

// late: seconds between the moment the particles are due and now, so that nothing depends on the frame rate
void Simulation::emit(uint32_t index, uint32_t emitter, uint32_t count, float late, const Origin& origin) {
    count = room(index, count);
    if (!count) return;
    Instance& instance = m_instances[index];
    Slot& slot = m_effects[instance.effect];
    const Emitter& e = emittersOf(instance)[emitter];
    const bool seeded = hasRandomTracks(e);
    const Vec3 dir = directionOf(e);
    const Mesh* mesh = e.shape == Shape::Mesh && meshes ? meshes(e.shapeMesh) : nullptr;
    Vec3 u, w;
    if (e.shape != Shape::Sphere) across(dir, u, w);
    std::vector<float> areas; // of the mesh's triangles, added up: a big one gets more particles
    if (mesh) {
        const auto at = [&](size_t i) { return mesh->positions[mesh->indices[i]]; };
        float sum = 0.0f;
        for (size_t t = 0; t + 2 < mesh->indices.size(); t += 3) areas.push_back(sum += length(cross(at(t + 1) - at(t), at(t + 2) - at(t))));
        if (sum <= 0.0f) mesh = nullptr;
    }
    const bool local = e.space == Space::Local, turn = turned(origin.rotation);
    const bool births = !slot.children[static_cast<size_t>(When::Birth)][emitter].empty(), deaths = !slot.children[static_cast<size_t>(When::Death)][emitter].empty();
    for (uint32_t i = 0; i < count; ++i) {
        // Uniform point in a sphere (rejection sampling) and direction: mixes the main direction and a random direction by spread
        Vec3 ball;
        do {
            ball = Vec3{m_rng.range(-1, 1), m_rng.range(-1, 1), m_rng.range(-1, 1)};
        } while (dot(ball, ball) > 1.0f);
        const float bl = length(ball);
        const Vec3 random = bl > 1e-4f ? ball * (1.0f / bl) : dir;
        const float spread = std::clamp(e.spread, 0.0f, 1.0f);
        Vec3 start = ball * e.radius, main = dir;
        switch (e.shape) { // the other shapes take their own random numbers, so a sphere's particles stay what they were in format 1
        case Shape::Sphere: break;
        case Shape::Cone:
        case Shape::Ring: {
            float a = 0.0f, b = 0.0f, r2 = 0.0f;
            do {
                a = m_rng.range(-1, 1), b = m_rng.range(-1, 1), r2 = a * a + b * b;
            } while (r2 > 1.0f || r2 < 1e-6f);
            const float scale = e.shape == Shape::Ring ? 1.0f / std::sqrt(r2) : 1.0f;
            const Vec3 out = u * (a * scale) + w * (b * scale);
            start = out * e.radius;
            // A cone opens: the farther from its middle, the more a particle leans outward
            if (e.shape == Shape::Cone) main = dir + out * (spread * 1.7f);
            break;
        }
        case Shape::Box: start = {m_rng.range(-0.5f, 0.5f) * e.shapeSize.x, m_rng.range(-0.5f, 0.5f) * e.shapeSize.y, m_rng.range(-0.5f, 0.5f) * e.shapeSize.z}; break;
        case Shape::Edge: start = e.shapeSize * m_rng.range(-0.5f, 0.5f); break;
        case Shape::Mesh:
            if (mesh) {
                const float pick = m_rng.next01() * areas.back();
                const size_t t = std::min<size_t>(static_cast<size_t>(std::upper_bound(areas.begin(), areas.end(), pick) - areas.begin()), areas.size() - 1) * 3;
                float a = m_rng.next01(), b = m_rng.next01();
                if (a + b > 1.0f) a = 1.0f - a, b = 1.0f - b;
                const Vec3 p0 = mesh->positions[mesh->indices[t]], p1 = mesh->positions[mesh->indices[t + 1]], p2 = mesh->positions[mesh->indices[t + 2]];
                start = p0 + (p1 - p0) * a + (p2 - p0) * b;
            }
            break;
        }
        Vec3 v = e.shape == Shape::Cone ? main : lerp(main, random, spread);
        const float vl = length(v);
        v = vl > 1e-4f ? v * (1.0f / vl) : random;
        Particle p;
        const float speed = e.speed * (1.0f - std::clamp(e.speedRandom, 0.0f, 1.0f) * m_rng.next01());
        if (local && slot.played[emitter]) { // in the effect's own space; worldPosition brings it to the world
            p.position = start;
            p.velocity = v * speed;
        } else {
            p.position = origin.position + (turn ? rotate(origin.rotation, start) : start);
            p.velocity = (turn ? rotate(origin.rotation, v) : v) * speed;
            if (e.inherit != 0.0f) p.velocity = p.velocity + origin.velocity * e.inherit;
            if (local) { // played by a particle: from there into the effect's space
                const Quat back = conjugate(instance.rotation);
                p.position = rotate(back, p.position - instance.position);
                p.velocity = rotate(back, p.velocity);
            }
        }
        p.lifetime = std::max(0.01f, e.lifetime * (1.0f - std::clamp(e.lifetimeRandom, 0.0f, 1.0f) * m_rng.next01()));
        p.rotation = m_rng.range(0.0f, kTwoPi);
        p.turn = (m_rng.next() & 1) ? 1.0f : -1.0f;
        if (seeded) p.seed = m_rng.next(); // only then: an effect without "a | b" keeps the numbers it had in format 1
        p.instance = index;
        p.emitter = emitter;
        p.order = (static_cast<uint64_t>(instance.play) << 32) | emitter;
        if (births) play(p, When::Birth, worldPosition(p), worldVelocity(p));
        if (late > 0.0f) {
            if (late <= kLongLate) move(p, e, instance, late);
            else
                for (float left = late; left > 0.0f && p.age < p.lifetime; left -= kMaxLateStep) move(p, e, instance, std::min(left, kMaxLateStep));
            if (births) playBirths(p, 0.0f);
        }
        if (p.age >= p.lifetime) {
            if (deaths && late <= kLongLate) play(p, When::Death, worldPosition(p), worldVelocity(p)); // not what a prewarm is long past
            continue;
        }
        m_particles.push_back(p);
        ++instance.alive;
        ++slot.alive;
    }
}

// ---------------------------------------------------------------- Emitters played by particles

// Notes what the particle's emitter plays at such a moment; runEvents plays it
void Simulation::play(const Particle& p, When when, Vec3 position, Vec3 velocity) {
    Instance& instance = m_instances[p.instance];
    for (const uint32_t child : m_effects[instance.effect].children[static_cast<size_t>(when)][p.emitter]) {
        const Emitter& e = emittersOf(instance)[child];
        const uint32_t count = scaled(e.count, instance);
        if (!count) continue;
        m_events.push_back({p.instance, child, {position, instance.rotation, velocity}, std::max(e.delay, 0.0f), count});
        ++instance.alive; // the play isn't over
    }
}

// `rate` of an emitter that plays at birth: it follows the particle for `duration`
void Simulation::playBirths(const Particle& p, float before) {
    Instance& instance = m_instances[p.instance];
    for (const uint32_t child : m_effects[instance.effect].children[static_cast<size_t>(When::Birth)][p.emitter]) {
        const Emitter& e = emittersOf(instance)[child];
        if (!(e.rate > 0.0f)) continue;
        const double perSecond = static_cast<double>(e.rate) * static_cast<double>(share(instance));
        const double from = std::max(static_cast<double>(before) - static_cast<double>(e.delay), 0.0);
        const double to = std::min(static_cast<double>(std::min(p.age, p.lifetime)) - static_cast<double>(e.delay), static_cast<double>(e.duration));
        if (to <= from || perSecond <= 0.0) continue;
        const double first = std::floor(from * perSecond + 1e-4), last = std::floor(to * perSecond + 1e-4);
        const Vec3 at = worldPosition(p), v = worldVelocity(p);
        for (double k = first + 1.0; k <= last && k - first <= 256.0; k += 1.0) {
            const float late = static_cast<float>(std::max(to - k / perSecond, 0.0));
            m_events.push_back({p.instance, child, {at - v * late, instance.rotation, v}, -late, 1});
            ++instance.alive;
        }
    }
}

void Simulation::runEvents(float dt) {
    for (Event& event : m_events) event.wait -= dt;
    // A particle that is born here may play others in turn: at most as many rounds as emitters can follow each other
    for (int rounds = 0; rounds < 8; ++rounds) {
        m_running.clear();
        std::erase_if(m_events, [&](const Event& event) {
            if (event.wait > 0.0f) return false;
            m_running.push_back(event);
            return true;
        });
        if (m_running.empty()) return;
        const std::vector<Event> running = std::move(m_running);
        for (const Event& event : running) {
            --m_instances[event.instance].alive;
            if (event.emitter < emittersOf(m_instances[event.instance]).size()) emit(event.instance, event.emitter, event.count, -event.wait, event.origin);
        }
    }
}

// ---------------------------------------------------------------- Motion

Vec3 Simulation::worldPosition(const Particle& p) const {
    const Instance& instance = m_instances[p.instance];
    if (emittersOf(instance)[p.emitter].space == Space::World) return p.position;
    return instance.position + rotate(instance.rotation, p.position);
}

Vec3 Simulation::worldVelocity(const Particle& p) const {
    const Instance& instance = m_instances[p.instance];
    if (emittersOf(instance)[p.emitter].space == Space::World) return p.velocity;
    return instance.velocity + rotate(instance.rotation, p.velocity);
}

void Simulation::move(Particle& p, const Emitter& e, const Instance& instance, float dt) {
    p.age += dt;
    const float life = std::min(p.age / p.lifetime, 1.0f);
    const bool local = e.space == Space::Local;
    const Quat back = conjugate(instance.rotation);
    const float gravity = valueOf(e.gravity, p, life, kMixGravity) * dt;
    if (local && turned(instance.rotation)) p.velocity = p.velocity + rotate(back, Vec3{0.0f, -gravity, 0.0f}); // down is the world's
    else p.velocity.y -= gravity;
    // Pushes, around the effect's place
    const Vec3 center = local ? Vec3{} : instance.position;
    const auto turnedBy = [&](Vec3 v) { return local || !turned(instance.rotation) ? v : rotate(instance.rotation, v); };
    if (e.vortex != 0.0f) {
        const Vec3 around = cross(turnedBy(directionOf(e)), p.position - center);
        const float len = length(around);
        if (len > 1e-4f) p.velocity = p.velocity + around * (e.vortex * dt / len);
    }
    if (e.attract != 0.0f) {
        const Vec3 to = center + turnedBy(e.attractTo) - p.position;
        const float len = length(to);
        if (len > 1e-3f) p.velocity = p.velocity + to * (e.attract * dt / std::max(len, 0.1f)); // softer close by, or it shoots through
    }
    if (e.noise != 0.0f) {
        const float drift = static_cast<float>(std::fmod(instance.time, 4096.0)) * e.noiseSpeed;
        p.velocity = p.velocity + curlNoise(p.position * (1.0f / std::max(e.noiseSize, 0.01f)) + Vec3{drift, drift * 0.71f, drift * 0.37f}) * (e.noise * dt);
    }
    const float keep = std::max(0.0f, 1.0f - valueOf(e.drag, p, life, kMixDrag) * dt);
    if (e.wind == Vec3{}) p.velocity = p.velocity * keep;
    else {
        const Vec3 wind = local ? rotate(back, e.wind) : e.wind;
        p.velocity = wind + (p.velocity - wind) * keep;
    }
    const Vec3 from = p.position;
    p.position = p.position + p.velocity * dt;
    p.rotation += valueOf(e.spin, p, life, kMixSpin) * kTwoPi * p.turn * dt;
    if (e.collide != Collide::None) collide(p, e, instance, from);
}

void Simulation::collide(Particle& p, const Emitter& e, const Instance& instance, Vec3 from) {
    const bool local = e.space == Space::Local;
    const auto world = [&](Vec3 at) { return local ? instance.position + rotate(instance.rotation, at) : at; };
    const Vec3 a = world(from), b = world(p.position);
    Hit hit;
    if (e.collide == Collide::Floor) {
        const float height = instance.position.y + e.floor;
        if (b.y >= height || a.y < height - 1e-3f) return; // above it, or born below
        const float t = a.y > b.y ? std::clamp((a.y - height) / (a.y - b.y), 0.0f, 1.0f) : 0.0f;
        hit = {lerp(a, b, t), {0.0f, 1.0f, 0.0f}};
        hit.position.y = height;
    } else if (!collider || !collider(a, b, hit)) return;
    Vec3 v = local ? rotate(instance.rotation, p.velocity) : p.velocity;
    const float into = -dot(v, hit.normal);
    if (into <= 0.0f) return;
    const Vec3 along = v + hit.normal * into;
    const bool rests = into < kRestSpeed;
    v = along * (1.0f - std::clamp(e.friction, 0.0f, 1.0f)) + hit.normal * (rests ? 0.0f : into * std::clamp(e.bounce, 0.0f, 1.0f));
    const Vec3 at = hit.position + hit.normal * 1e-3f; // off the surface, or the next step starts inside it
    if (!rests) {
        p.age += p.lifetime * std::clamp(e.hitLoss, 0.0f, 1.0f);
        play(p, When::Collision, at, v);
    }
    p.position = local ? rotate(conjugate(instance.rotation), at - instance.position) : at;
    p.velocity = local ? rotate(conjugate(instance.rotation), v) : v;
}

void Simulation::step(float dt) {
    if (dt > 0.0f)
        for (Instance& instance : m_instances)
            if (instance.used) instance.velocity = (instance.position - instance.before) * (1.0f / dt), instance.time += dt;
    for (Particle& p : m_particles) {
        const Instance& instance = m_instances[p.instance];
        const float before = p.age;
        move(p, emittersOf(instance)[p.emitter], instance, dt);
        if (!m_effects[instance.effect].children[static_cast<size_t>(When::Birth)][p.emitter].empty()) playBirths(p, before);
    }
    std::erase_if(m_particles, [this](const Particle& p) {
        const bool over = p.age >= p.lifetime;
        if (over) {
            play(p, When::Death, worldPosition(p), worldVelocity(p));
            gone(p);
        }
        return over;
    });
    m_sorted = m_particles.size();
    for (uint32_t i = 0; i < m_instances.size() && m_live; ++i)
        if (m_instances[i].used && m_instances[i].emitting) emission(i, dt, false);
    runEvents(dt);
    for (uint32_t i = 0; i < m_instances.size(); ++i) {
        m_instances[i].before = m_instances[i].position;
        release(i);
    }
    sortParticles();
}

// ---------------------------------------------------------------- Drawing

void Simulation::draw(std::vector<Drawn>& out) const { draw(out, nullptr); }

uint32_t Simulation::draw(std::vector<Drawn>& out, const std::function<bool(Vec3, float)>& visible) const {
    out.reserve(out.size() + m_particles.size());
    uint32_t hidden = 0;
    const auto drawOne = [&](const Particle& p, const Emitter& e) {
        const float life = std::clamp(p.age / p.lifetime, 0.0f, 1.0f);
        Drawn d;
        d.position = e.space == Space::Local ? worldPosition(p) : p.position;
        d.size = valueOf(e.size, p, life, kMixSize);
        d.color = valueOf(e.color, p, life, kMixColor);
        d.rotation = p.rotation;
        d.softness = e.softness;
        d.softDepth = e.softDepth;
        d.blend = e.blend;
        out.push_back(d);
    };
    for (size_t i = 0; i < m_particles.size();) { // one play after another: `order` starts with the play
        const Instance& instance = m_instances[m_particles[i].instance];
        const std::vector<Emitter>& emitters = emittersOf(instance);
        const size_t start = out.size();
        size_t end = i;
        for (; end < m_particles.size() && m_particles[end].instance == m_particles[i].instance; ++end) drawOne(m_particles[end], emitters[m_particles[end].emitter]);
        i = end;
        if (!visible) continue;
        Vec3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};
        for (size_t k = start; k < out.size(); ++k) {
            const Vec3 at = out[k].position;
            const float half = out[k].size * 0.70711f; // the square's corner, turned any way
            lo = {std::min(lo.x, at.x - half), std::min(lo.y, at.y - half), std::min(lo.z, at.z - half)};
            hi = {std::max(hi.x, at.x + half), std::max(hi.y, at.y + half), std::max(hi.z, at.z + half)};
        }
        if (visible(lerp(lo, hi, 0.5f), length(hi - lo) * 0.5f)) continue;
        hidden += static_cast<uint32_t>(out.size() - start);
        out.resize(start);
    }
    return hidden;
}

void Simulation::clear() {
    m_particles.clear();
    m_sorted = 0;
    m_events.clear();
    m_instances.clear();
    m_free.clear();
    m_live = 0;
    for (Slot& slot : m_effects) slot.alive = 0;
}

// ---------------------------------------------------------------- About an effect

bool loops(const Effect& effect) {
    return std::any_of(effect.emitters.begin(), effect.emitters.end(), [](const Emitter& e) { return e.from.empty() && e.loop == Loop::Yes; });
}

float playLength(const Effect& effect) {
    std::vector<Emitter> emitters;
    for (const Emitter& e : effect.emitters) emitters.push_back(resolved(e, effect.params));
    float longest = 0.01f;
    for (size_t i = 0; i < emitters.size(); ++i) {
        float length = 0.0f;
        for (int at = static_cast<int>(i); at >= 0; at = sourceOf(effect, static_cast<size_t>(at))) {
            const Emitter& e = emitters[static_cast<size_t>(at)];
            const bool runs = e.from.empty() ? e.rate > 0.0f || e.distance > 0.0f || !e.bursts.empty() || e.loop == Loop::Yes : false;
            length += std::max(e.delay, 0.0f) + std::max(e.lifetime, 0.01f) + (runs ? std::max(e.duration, 0.0f) : 0.0f);
        }
        if (!sourceMissing(effect, i)) longest = std::max(longest, length);
    }
    return longest;
}

Cost measureCost(const Effect& effect) {
    constexpr float kStep = 1.0f / 60.0f;
    constexpr int kMaxSteps = 60 * 60; // a minute: a longer life has long been past its peak
    constexpr int kMaxEndlessSteps = 60 * 10;
    const float height = 2.0f * kCostDistance * std::tan(3.14159265f / 6.0f), screen = height * height * 16.0f / 9.0f;
    Cost cost;
    Simulation sim;
    std::vector<Drawn> drawn;
    cost.endless = loops(effect);
    const uint32_t index = sim.add(effect);
    int steps = kMaxSteps;
    if (cost.endless) { // held, or it would stop after a round. Two rounds and the longest life: by then it is as full as it gets
        sim.play(index, {});
        steps = std::clamp(static_cast<int>(playLength(effect) * 2.0f / kStep), 1, kMaxEndlessSteps);
    } else sim.spawn(index, {});
    for (int i = 0; i < steps && !sim.idle(); ++i) {
        drawn.clear();
        sim.draw(drawn);
        float area = 0.0f;
        for (const Drawn& d : drawn) area += std::min(d.size * d.size, screen); // the renderer draws the whole square
        if (area / screen > cost.screens) cost.screens = area / screen, cost.worstAt = static_cast<float>(i) * kStep;
        cost.particles = std::max(cost.particles, static_cast<uint32_t>(drawn.size()));
        sim.step(kStep);
        cost.seconds = static_cast<float>(i + 1) * kStep;
    }
    if (cost.endless) cost.seconds = playLength(effect);
    return cost;
}

} // namespace mkfx

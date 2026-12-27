#pragma once

// The particle update of the engine (module-feedback) and of MkFx's preview: random numbers (PCG32 with the feedback seed), spawn shape,
// integration and look over life. View side only: never part of a game's simulation.
#include "mkfx/Effect.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace mkfx {

// The engine's core/Random.h Pcg32
struct Pcg32 {
    uint64_t state = 0, inc = 1;
    explicit Pcg32(uint64_t seed = 0x853c49e6748fea9bull, uint64_t sequence = 0xda3e39cb94b95bdbull);
    uint32_t next();
    float next01() { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }
    float range(float lo, float hi) { return lo + (hi - lo) * next01(); }
};

inline constexpr uint64_t kFeedbackSeed = 0x6d65616c6b6974ull;
inline constexpr uint32_t kMaxParticles = kMaxCount;

struct Particle {
    Vec3 position, velocity;
    float age = 0.0f, lifetime = 1.0f;
    float rotation = 0.0f, turn = 1.0f; // turn: the spin's sign
    uint32_t seed = 0;                  // for "a | b" values
    uint32_t instance = 0, emitter = 0;
    uint64_t order = 0; // which play and which of its emitters: the drawing order
};

// What the renderer gets per particle (render::Particle without the packing)
struct Drawn {
    Vec3 position;
    float size = 0.0f, rotation = 0.0f, softness = 0.0f, softDepth = 0.0f;
    Color color;
    Blend blend = Blend::Add;
};

// All live particles of a set of effects. Effects are added once and played by number; setting one again (hot reload, an edit in MkFx)
// changes particles already in flight
class Simulation {
public:
    explicit Simulation(uint64_t seed = kFeedbackSeed) : m_rng(seed) {}
    uint32_t add(const Effect& effect);
    void set(uint32_t effect, const Effect& value);
    const Effect& effect(uint32_t index) const { return m_effects[index].value; }

    // Plays an effect once. strength 0..1 scales the particle counts
    void spawn(uint32_t effect, Vec3 position, float strength = 1.0f);
    void step(float dt);
    // Appends, back to front as the files say: an effect played later is in front, in it a later emitter, in that a particle born later
    void draw(std::vector<Drawn>& out) const;
    void clear();
    const std::vector<Particle>& particles() const { return m_particles; }
    bool idle() const { return m_live == 0; } // nothing alive and nothing waiting for its delay

private:
    struct Slot {
        Effect value;
        std::vector<Emitter> emitters; // value's, with the parameters multiplied in
    };
    // One spawn, kept until its last particle is gone
    struct Instance {
        uint32_t effect = 0;
        Vec3 position;
        float strength = 1.0f, time = 0.0f;
        uint32_t alive = 0, play = 0; // play: counts up with every spawn
        bool used = false, emitting = false;
    };
    void emit(uint32_t instance, uint32_t emitter, uint32_t count, float late);
    void emission(uint32_t instance, float from, float to, bool first);
    void release(uint32_t instance);
    void sortParticles();
    static void move(Particle& p, const Emitter& e, float dt);

    Pcg32 m_rng;
    std::vector<Slot> m_effects;
    std::vector<Instance> m_instances;
    std::vector<uint32_t> m_free; // unused instances
    uint32_t m_live = 0;          // used instances
    std::vector<Particle> m_particles; // by order, then by birth
    uint32_t m_plays = 0;
    bool m_unsorted = false; // a delayed emitter added particles behind newer ones
};

// A particle's fixed mix (0..1) for one of its "a | b" values; what: any number per value
float particleMix(uint32_t seed, uint32_t what);

// What one play at full strength asks of the game. Particles are cheap to move; the pixels they cover on top of each other are what
// slows a frame down, so that is counted in screens: 1.0 = every pixel of the screen drawn once
inline constexpr float kCostDistance = 5.0f; // meters from the camera (60 degrees up and down, 16:9)
inline constexpr float kHeavyScreens = 2.0f; // more than this is worth a second look
struct Cost {
    uint32_t particles = 0;  // the most alive at once
    float screens = 0.0f;    // the most drawn in a frame; a particle bigger than the screen counts as one screen
    float worstAt = 0.0f;    // seconds after the start
    float seconds = 0.0f;    // until the last particle is gone
};
Cost measureCost(const Effect& effect);

// How long one play lasts at most: the longest delay and lifetime (lifetimeRandom only shortens)
float playLength(const Effect& effect);

} // namespace mkfx

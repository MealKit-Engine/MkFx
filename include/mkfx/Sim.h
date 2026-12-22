#pragma once

// The engine's particle update, without the engine (module-feedback Feedback.cpp Player::Impl spawn/step/addParticles):
// the same random numbers (PCG32 with the feedback seed), spawn shape, integration and look over life. MkFx previews
// with it, so what the preview shows is what the game shows. Keep it in step with Feedback.cpp.
#include "mkfx/Effect.h"

#include <cstdint>
#include <vector>

namespace mkfx {

// core/Random.h Pcg32
struct Pcg32 {
    uint64_t state = 0, inc = 1;
    explicit Pcg32(uint64_t seed = 0x853c49e6748fea9bull, uint64_t sequence = 0xda3e39cb94b95bdbull);
    uint32_t next();
    float next01() { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }
    float range(float lo, float hi) { return lo + (hi - lo) * next01(); }
};

inline constexpr uint64_t kFeedbackSeed = 0x6d65616c6b6974ull; // Feedback.cpp Player::Impl::rng
inline constexpr uint32_t kMaxParticles = 16384;              // render::kMaxParticlesPerFrame (mkrender/Renderer.h)

struct Spark {
    Vec3 position, velocity;
    float age = 0.0f, lifetime = 1.0f;
    float rotation = 0.0f, spin = 0.0f;
};

// What the renderer gets per particle (render::Particle without the packing)
struct Drawn {
    Vec3 position;
    float size = 0.0f, rotation = 0.0f, softness = 0.0f;
    Color color;
    bool additive = false;
};

// One effect's live particles. The effect is read each step, so edits change particles already in flight (as the
// engine's hot reload does)
class Emitter {
public:
    explicit Emitter(uint64_t seed = kFeedbackSeed) : m_rng(seed) {}
    void spawn(const Effect& fx, Vec3 position, float strength = 1.0f);
    void step(const Effect& fx, float dt);
    void draw(const Effect& fx, std::vector<Drawn>& out) const;
    void clear() { m_sparks.clear(); }
    const std::vector<Spark>& sparks() const { return m_sparks; }

private:
    Pcg32 m_rng;
    std::vector<Spark> m_sparks;
};

uint32_t mixColor(Color a, Color b, float t); // Feedback.cpp mixColor (per channel in sRGB bytes)
// Feedback.cpp sizeOverLife, colorOverLife: from start through the keys to end, straight between them. life: 0..1
float sizeOverLife(const Effect& fx, float life);
Color colorOverLife(const Effect& fx, float life);

// What one burst at full strength asks of the game. Particles are cheap to move; the pixels they cover on top of each other are what
// slows a frame down, so that is counted in screens: 1.0 = every pixel of the screen drawn once
inline constexpr float kCostDistance = 5.0f; // meters from the camera (60 degrees up and down, 16:9)
inline constexpr float kHeavyScreens = 2.0f; // more than this for one burst is worth a second look
struct Cost {
    uint32_t particles = 0;  // the most alive at once
    float screens = 0.0f;    // the most drawn in a frame; a particle bigger than the screen counts as one screen
    float worstAt = 0.0f;    // seconds after the burst starts
    float seconds = 0.0f;    // until the last particle is gone
};
Cost measureCost(const Effect& fx);

// How long a burst lasts: the longest lifetime (lifetimeRandom only shortens)
inline float burstLength(const Effect& fx) { return fx.lifetime > 0.01f ? fx.lifetime : 0.01f; }

} // namespace mkfx

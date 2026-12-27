#pragma once

// What a game does together with an effect: the reactions of the project's .feedback files that play it, with their sound, light, shake, flash and the
// rest. Read and played as the engine does (module-feedback Feedback.h Reaction, Feedback.cpp fire), as far as a preview without a game can: no decals,
// no object that is hit. No window and no renderer: tests/EffectTests.cpp uses it.
#include "mkfx/Effect.h"

#include <string>
#include <string_view>
#include <vector>

namespace mkfx::tool {

struct Reaction {
    std::string name, effect, sound, soundParam, positionFrom = "position";
    float strengthFull = 1.0f;
    float shake = 0.0f, shakeSeconds = 0.25f, shakeFrequency = 18.0f, shakeRange = 30.0f;
    float flash = 0.0f, flashSeconds = 0.12f;
    Color flashColor;
    float hitStop = 0.0f;
    float light = 0.0f, lightRange = 4.0f, lightSeconds = 0.15f;
    Color lightColor;
    Vec3 lightOffset{0.0f, 0.5f, 0.0f};
    float bloomKick = 0.0f, exposureKick = 0.0f, kickSeconds = 0.2f;
    float shockwave = 0.0f, shockwaveRadius = 6.0f, shockwaveSeconds = 0.6f, shockwaveWidth = 0.35f;
    bool operator==(const Reaction&) const = default;
};

// Fields that a preview has no use for are skipped, wrong values keep the default: the engine's log and panel tell about them
std::vector<Reaction> readReactions(std::string_view text);
// Those that play the effect, of all .feedback files of the project
std::vector<Reaction> projectReactions(const std::string& project, const std::string& effect);

// What a frame gets from the reactions that run
struct ReactionFrame {
    struct Light {
        Vec3 position, color; // linear, times its strength
        float range = 0.0f;
    };
    struct Ring {
        Vec3 position;
        float radius = 0.0f, strength = 0.0f, width = 0.0f;
    };
    Vec3 shake; // of the camera
    Vec3 tint;  // linear
    float tintAmount = 0.0f, bloom = 0.0f, exposure = 0.0f;
    std::vector<Light> lights;
    std::vector<Ring> rings;
};

class ReactionPlayer {
public:
    void play(const Reaction& reaction, Vec3 position, float strength);
    void step(float dt);
    bool stopped() const { return m_time < m_stopUntil; } // hit stop: particles stand still
    ReactionFrame frame(Vec3 focus) const; // focus: the point the camera looks at
    bool idle() const { return m_running.empty(); }
    void clear() { m_running.clear(), m_stopUntil = 0.0; }

private:
    struct Running {
        Reaction what;
        Vec3 position;
        float strength = 1.0f, phase = 0.0f;
        double start = 0.0;
    };
    std::vector<Running> m_running;
    double m_time = 0.0, m_stopUntil = 0.0;
    unsigned m_shakes = 0;
};

Vec3 linearColor(Color c); // gamma 2, as the engine has it for lights

} // namespace mkfx::tool

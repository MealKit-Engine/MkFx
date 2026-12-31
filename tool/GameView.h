#pragma once

// The preview as the game draws it: the particles, the ground or a scene of the project behind them, fog, tone mapping, the lights and rings of a
// reaction, all through mkrender. It draws into a window that is never shown and gives the picture back, so the tool's own window stays as it is.
// Without a graphics card that can (or in a build without the shader compiler) init says why, and the app draws its simple preview.
#include "Images.h"
#include "Reaction.h"
#include "View.h"
#include "mkfx/Sim.h"

#include <memory>
#include <string>

namespace mkfx::tool {

struct ViewSettings {
    enum class Behind { Nothing, Floor, File };
    Behind behind = Behind::Nothing;
    std::string file;        // Behind::File: a scene or a model of the project, relative to assets
    Color background = Color::rgb(18, 20, 26);
    float fog = 0.0f;        // density per meter
    float exposure = 0.0f;   // EV
    bool toneMapping = true, softFade = true, shadows = true;
    bool overdraw = false;   // how often each pixel is drawn, as a heat map
    bool grid = false;       // Behind::Nothing: lines on the ground
    float ground = 0.0f;     // its height
    bool bare = false;       // nothing added to the particles' own light: no bloom (--bake)
    bool operator==(const ViewSettings&) const = default;
};

class GameView {
public:
    GameView();
    ~GameView();
    GameView(const GameView&) = delete;
    GameView& operator=(const GameView&) = delete;

    bool init(std::string& why); // SDL's video has to run
    bool ready() const;
    std::string device() const;
    void shutdown();
    void setProject(const std::string& project);
    bool gpuParticles() const;
    // wait: for shaders that are still being compiled (a picture for a check). Without, particles are drawn without them until they are ready
    bool draw(Simulation& particles, const View& view, uint32_t width, uint32_t height, const ViewSettings& settings, const ReactionFrame& reaction, Image& out, bool wait = false);
    // What went wrong with files (a texture, a model, a shader), empty: nothing. As of the last draw
    const std::string& problem() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

} // namespace mkfx::tool

#include "Bake.h"

#include "Model.h"
#include "Strings.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace mkfx::tool {
namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr float kLongest = 30.0f; // seconds of an effect that are looked at

struct Player {
    Simulation particles;
    ShapeMeshes meshes;
    float time = 0.0f;
    Player(const std::string& project, const Effect& fx) {
        meshes.setProject(project);
        particles.meshes = [this](const std::string& file) { return meshes.get(file); };
        particles.collider = [](Vec3 from, Vec3 to, Hit& hit) { return meetGround(0.0f, from, to, hit); };
        particles.play(particles.add(fx), Vec3{});
    }
    void run(float until) {
        for (; time + kStep * 0.5f < until; time += kStep) particles.step(kStep);
    }
};

float linear(uint8_t c) {
    const float s = static_cast<float>(c) / 255.0f;
    return s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f);
}
uint8_t encoded(float v) {
    v = std::clamp(v, 0.0f, 1.0f);
    return static_cast<uint8_t>((v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f) * 255.0f + 0.5f);
}

// One moment with transparency, premultiplied and linear (r, g, b, a per pixel): drawn over black and over white, what differs is what the
// background still shows through. Added light counts as far as its brightest channel covers
bool shoot(GameView& view, Player& player, const View& camera, uint32_t cell, std::vector<float>& out) {
    ViewSettings settings;
    settings.toneMapping = false, settings.softFade = false, settings.shadows = false, settings.bare = true;
    Image on[2];
    for (int white = 0; white < 2; ++white) {
        settings.background = white ? Color::rgb(255, 255, 255) : Color::rgb(0, 0, 0);
        for (int i = 0; i < 2; ++i) // the first may still wait for a texture
            if (!view.draw(player.particles, camera, cell, cell, settings, {}, on[white], true)) return false;
        if (on[white].width != cell || on[white].height != cell) return false;
    }
    out.assign(static_cast<size_t>(cell) * cell * 4, 0.0f);
    for (size_t i = 0; i < out.size(); i += 4) {
        float alpha = 0.0f;
        for (size_t c = 0; c < 3; ++c) {
            const float black = linear(on[0].rgba[i + c]), white = linear(on[1].rgba[i + c]);
            out[i + c] = black;
            alpha = std::max(alpha, 1.0f - (white - black));
        }
        out[i + 3] = std::clamp(alpha, 0.0f, 1.0f);
    }
    return true;
}

} // namespace

bool bake(GameView& view, const BakeJob& job, Baked& out, std::string& error) {
    const uint32_t columns = std::clamp(job.columns, 1u, 16u), rows = std::clamp(job.rows, 1u, 16u), cells = columns * rows;
    const uint32_t cell = std::clamp(job.cell, 16u, kMaxPicture / std::max(columns, rows));
    const bool loop = loops(job.effect);
    const float length = std::min(playLength(job.effect), kLongest);
    float round = 0.0f; // of a loop: the longest duration of a looping emitter
    for (const Emitter& e : job.effect.emitters)
        if (e.loop == Loop::Yes && e.from.empty()) round = std::max(round, std::clamp(e.duration, 0.1f, kLongest));
    // A loop is taken once it has filled up; else from just after the start to just before the last particle is gone
    const float from = loop ? length : 0.0f, span = loop ? round : length;
    const auto moment = [&](uint32_t i) {
        return from + span * (loop ? static_cast<float>(i) : static_cast<float>(i) + 0.5f) / static_cast<float>(cells);
    };

    // What all the moments cover, seen from the front
    float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
    {
        Player player(job.project, job.effect);
        std::vector<Drawn> drawn;
        for (uint32_t i = 0; i < cells; ++i) {
            player.run(moment(i));
            drawn.clear();
            player.particles.draw(drawn);
            for (const Drawn& d : drawn) {
                if (d.color.a() < 8) continue;
                const float half = std::max(d.size, d.sizeEnd) * 0.6f;
                const float x = half + (d.flat ? 0.0f : std::fabs(d.axis.x)), y = half + (d.flat ? 0.0f : std::fabs(d.axis.y));
                lo[0] = std::min(lo[0], d.position.x - x), hi[0] = std::max(hi[0], d.position.x + x);
                lo[1] = std::min(lo[1], d.position.y - y), hi[1] = std::max(hi[1], d.position.y + y);
            }
        }
    }
    if (lo[0] > hi[0]) {
        error = tr("there is nothing to see in this effect");
        return false;
    }
    const float half = std::max({(hi[0] - lo[0]) * 0.5f, (hi[1] - lo[1]) * 0.5f, 0.05f}) * 1.04f;
    const float middle[2] = {(lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f};
    const float distance = half / std::tan(kFov * 0.5f);
    const View camera = makeView(0.0f, 0.0f, std::max(distance, 0.1f), ImVec2(0, 0), ImVec2(static_cast<float>(cell), static_cast<float>(cell)), {middle[0], middle[1], 0.0f});

    out = {};
    out.seconds = span, out.size = half * 2.0f;
    out.image.width = cell * columns, out.image.height = cell * rows;
    out.image.rgba.assign(static_cast<size_t>(out.image.width) * out.image.height * 4, 0);
    Player first(job.project, job.effect), next(job.project, job.effect); // next: a round later, to close a loop
    std::vector<float> a, b;
    for (uint32_t i = 0; i < cells; ++i) {
        first.run(moment(i));
        bool ok = shoot(view, first, camera, cell, a);
        if (ok && loop) {
            next.run(moment(i) + span);
            ok = shoot(view, next, camera, cell, b);
            const float t = static_cast<float>(i) / static_cast<float>(cells);
            for (size_t k = 0; ok && k < a.size(); ++k) a[k] = b[k] + (a[k] - b[k]) * t;
        }
        if (!ok) {
            error = view.problem().empty() ? tr("the renderer gave no picture") : view.problem();
            return false;
        }
        for (uint32_t y = 0; y < cell; ++y)
            for (uint32_t x = 0; x < cell; ++x) {
                const size_t k = (static_cast<size_t>(y) * cell + x) * 4;
                const size_t at = (static_cast<size_t>((i / columns) * cell + y) * out.image.width + (i % columns) * cell + x) * 4;
                const float alpha = a[k + 3];
                if (alpha < 1.0f / 255.0f) continue;
                for (size_t c = 0; c < 3; ++c) out.image.rgba[at + c] = encoded(a[k + c] / alpha);
                out.image.rgba[at + 3] = static_cast<uint8_t>(alpha * 255.0f + 0.5f);
            }
    }
    if (!view.problem().empty()) {
        error = view.problem();
        return false;
    }
    return true;
}

int bakeToFile(const BakeJob& job, const std::string& out) {
    std::string error;
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11,wayland");
    Baked baked;
    bool ok = SDL_Init(SDL_INIT_VIDEO);
    {
        GameView view;
        ok = ok && view.init(error);
        if (ok) {
            view.setProject(job.project);
            ok = bake(view, job, baked, error) && (saveImage(out, baked.image) || (error = "cannot write " + out, false));
        } else if (error.empty()) error = SDL_GetError();
        view.shutdown();
    }
    SDL_Quit();
    if (!ok) {
        std::printf("BAKE FAIL %s\n", error.c_str());
        return 1;
    }
    std::printf("BAKE ok %s: %u x %u pixels, columns %u, rows %u, %.2f s, a cell is %.2f m\n", out.c_str(), baked.image.width, baked.image.height,
                std::clamp(job.columns, 1u, 16u), std::clamp(job.rows, 1u, 16u),
                static_cast<double>(baked.seconds), static_cast<double>(baked.size));
    return 0;
}

} // namespace mkfx::tool

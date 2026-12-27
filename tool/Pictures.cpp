#include "Pictures.h"

#include "Model.h"
#include "ProjectFiles.h"

#include <mkcontract/Files.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace mkfx::tool {
namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr uint32_t kGoldenWidth = 320, kGoldenHeight = 240;
constexpr float kMoments[] = {0.12f, 0.4f, 0.75f}; // of the effect's length
constexpr float kLongest = 10.0f;                  // seconds: of an effect without an end
constexpr int kThreshold = 8;                      // of 255 per channel, like MkRender's golden pictures
constexpr double kMostOff = 0.5;                   // percent of the pixels

struct Video { // a renderer needs a window, a window needs SDL
    bool ok = false;
    GameView view;
    std::string why;
    Video() {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11,wayland");
        ok = SDL_Init(SDL_INIT_VIDEO) && view.init(why);
        if (!ok && why.empty()) why = SDL_GetError();
    }
    ~Video() {
        view.shutdown();
        SDL_Quit();
    }
};

struct Player {
    Simulation particles;
    ShapeMeshes meshes;
    float time = 0.0f;
    Player(const std::string& project, const Effect& fx, float ground) {
        meshes.setProject(project);
        particles.meshes = [this](const std::string& file) { return meshes.get(file); };
        particles.collider = [ground](Vec3 from, Vec3 to, Hit& hit) { return meetGround(ground, from, to, hit); };
        particles.play(particles.add(fx), Vec3{});
    }
    void run(float until) {
        for (; time + kStep * 0.5f < until; time += kStep) particles.step(kStep);
    }
};

bool readEffect(const std::string& project, const std::string& name, Effect& fx) {
    std::string text;
    return mkcontract::readFile(effectFile(project, name), text) && parse(text, fx, nullptr, nullptr, baseFiles(project));
}

// The same frame a few times: shadows and what looks at the frame before settle
bool shoot(GameView& view, Player& player, uint32_t width, uint32_t height, const ViewSettings& settings, Image& out) {
    const View camera = makeView(0.6f, 0.35f, 6.0f, ImVec2(0, 0), ImVec2(static_cast<float>(width), static_cast<float>(height)));
    bool ok = false;
    for (int i = 0; i < 3; ++i) ok = view.draw(player.particles, camera, width, height, settings, {}, out, true);
    return ok && out.width == width && out.height == height;
}

} // namespace

int takePicture(const PictureJob& job) {
    const auto fail = [&](const std::string& why) {
        std::printf("PICTURE FAIL %s: %s\n", job.effect.c_str(), why.c_str());
        return 1;
    };
    Effect fx;
    if (job.project.empty() || job.effect.empty()) return fail("--project <folder> and --file <effect> are missing");
    if (!readEffect(job.project, job.effect, fx)) return fail("cannot read it in " + job.project + "/assets/effects");
    Video video;
    if (!video.ok) return fail(video.why);
    video.view.setProject(job.project);
    Player player(job.project, fx, job.view.ground);
    player.run(std::min(job.at, 60.0f));
    Image image;
    if (!shoot(video.view, player, job.width, job.height, job.view, image)) return fail("the renderer gave no picture");
    if (!saveImage(job.out, image)) return fail("cannot write " + job.out);
    if (!video.view.problem().empty()) return fail(video.view.problem());
    std::printf("PICTURE ok %s\n", job.out.c_str());
    return 0;
}

int checkPictures(const PictureJob& job, bool update) {
    if (job.project.empty()) {
        std::printf("GOLDEN FAIL: --project <folder> is missing\n");
        return 1;
    }
    std::vector<std::string> names = effectNames(job.project);
    if (!job.effect.empty()) std::erase_if(names, [&](const std::string& n) { return n != job.effect; });
    if (names.empty()) {
        std::printf("GOLDEN %s no effect %s in %s/assets/effects\n", job.effect.empty() ? "ok" : "FAIL", job.effect.c_str(), job.project.c_str());
        return job.effect.empty() ? 0 : 1;
    }
    Video video;
    if (!video.ok) {
        std::printf("GOLDEN SKIP: %s\n", video.why.c_str());
        return update ? 1 : 0;
    }
    video.view.setProject(job.project);
    ViewSettings settings = job.view;
    settings.behind = ViewSettings::Behind::Floor;
    settings.fog = 0.02f;
    settings.background = Color::rgb(60, 72, 92);
    int bad = 0;
    for (const std::string& name : names) {
        const std::string file = mkcontract::joinPath(job.project, std::string(kGoldenFolder) + "/" + name + ".png");
        const std::string failed = mkcontract::joinPath(job.project, "build/effects/" + name);
        const auto fail = [&](const std::string& why) {
            std::printf("GOLDEN FAIL %s: %s\n", name.c_str(), why.c_str());
            ++bad;
        };
        Effect fx;
        if (!readEffect(job.project, name, fx)) {
            fail("cannot read it");
            continue;
        }
        Player player(job.project, fx, 0.0f);
        const float length = std::min(playLength(fx), kLongest);
        Image sheet{kGoldenWidth * static_cast<uint32_t>(std::size(kMoments)), kGoldenHeight, {}};
        sheet.rgba.resize(static_cast<size_t>(sheet.width) * sheet.height * 4);
        bool drawn = true;
        for (size_t i = 0; i < std::size(kMoments) && drawn; ++i) {
            player.run(length * kMoments[i]);
            Image image;
            drawn = shoot(video.view, player, kGoldenWidth, kGoldenHeight, settings, image);
            for (uint32_t y = 0; drawn && y < kGoldenHeight; ++y)
                std::copy_n(&image.rgba[static_cast<size_t>(y) * kGoldenWidth * 4], kGoldenWidth * 4, &sheet.rgba[(static_cast<size_t>(y) * sheet.width + i * kGoldenWidth) * 4]);
        }
        if (!drawn) {
            fail("the renderer gave no picture");
            continue;
        }
        if (const std::string& problem = video.view.problem(); !problem.empty()) {
            fail(problem);
            continue;
        }
        if (update) {
            if (!saveImage(file, sheet)) fail("cannot write " + file);
            else std::printf("GOLDEN written %s\n", file.c_str());
            continue;
        }
        Image want;
        std::string error;
        if (!loadImage(file, want, error)) {
            fail("no golden picture yet (--update makes it): " + error);
            continue;
        }
        size_t off = 0;
        if (want.width != sheet.width || want.height != sheet.height) off = sheet.rgba.size() / 4;
        else {
            Image diff = sheet;
            for (size_t i = 0; i < sheet.rgba.size(); i += 4) {
                int most = 0;
                for (size_t c = 0; c < 3; ++c) most = std::max(most, std::abs(static_cast<int>(sheet.rgba[i + c]) - static_cast<int>(want.rgba[i + c])));
                const bool other = most > kThreshold;
                off += other;
                for (size_t c = 0; c < 3; ++c) diff.rgba[i + c] = other ? (c ? 0 : 255) : static_cast<uint8_t>(sheet.rgba[i + c] / 3);
            }
            if (100.0 * static_cast<double>(off) > kMostOff * static_cast<double>(sheet.rgba.size() / 4)) saveImage(failed + "-diff.png", diff);
        }
        const double percent = 100.0 * static_cast<double>(off) / static_cast<double>(sheet.rgba.size() / 4);
        if (percent > kMostOff) {
            saveImage(failed + ".png", sheet);
            char text[64];
            std::snprintf(text, sizeof(text), "%.2f%% of the pixels are different, see ", percent);
            fail(text + failed + ".png");
        } else std::printf("GOLDEN ok %s (%.2f%%)\n", name.c_str(), percent);
    }
    return bad ? 1 : 0;
}

} // namespace mkfx::tool

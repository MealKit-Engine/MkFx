// MkFx executable: SDL3 window + SDL_Renderer + Dear ImGui (docking), through MkKit. The screen is App.
//   MkFx [--project <MealKit project folder>] [--file <effect name or .fx path>] [--lang ko|en] [--command <name>]
//        [--palette <text>] [--frames N --capture <png>]
//   MkFx --check <file.fx>...   reads each file like the engine and prints its problems (exit code 1 if any)
//   MkFx --cost --project <folder> [--file <name>] [--max-screens <n>]   what one burst of each effect costs, heaviest first (mkfx/Sim.h
//        Cost); exit code 1 when one draws more than n screens (none given: only prints)
#include "App.h"

#include "mkfx/Sim.h"

#include <mkcontract/Files.h>
#include <mkkit/SdlApp.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>
#include "kAppIconPng.h" // the app icon PNG (CMakeLists.txt mkkit_embed_file)

namespace {

int check(const std::vector<std::string>& files) {
    int bad = 0;
    for (const std::string& file : files) {
        std::string text;
        if (!mkcontract::readFile(file, text)) {
            std::printf("FX FAIL %s: cannot read\n", file.c_str());
            ++bad;
            continue;
        }
        mkfx::Effect fx;
        std::vector<mkfx::Problem> problems;
        const bool ok = mkfx::parse(text, fx, &problems);
        for (const mkfx::Problem& p : problems) std::printf("%s(%d): %s\n", file.c_str(), p.line, p.message.c_str());
        if (!ok || !problems.empty()) ++bad;
        std::printf("FX %s %s\n", ok && problems.empty() ? "ok" : "FAIL", file.c_str());
    }
    return bad ? 1 : 0;
}

int costs(const std::string& project, const std::string& only, float maxScreens) {
    struct Line {
        std::string name;
        mkfx::Cost cost;
    };
    std::vector<Line> lines;
    std::error_code ec;
    int bad = 0;
    for (std::filesystem::directory_iterator it(mkcontract::pathOf(project) / "assets" / mkfx::kFolder, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() != mkfx::kExtension) continue;
        const std::string name = mkcontract::utf8Of(it->path().stem());
        if (!only.empty() && name != only) continue;
        std::string text;
        mkfx::Effect fx;
        if (!mkcontract::readFile(mkcontract::utf8Of(it->path()), text) || !mkfx::parse(text, fx)) {
            std::printf("COST FAIL %s: cannot read\n", name.c_str());
            ++bad;
            continue;
        }
        lines.push_back({name, mkfx::measureCost(fx)});
    }
    std::sort(lines.begin(), lines.end(), [](const Line& a, const Line& b) { return a.cost.screens != b.cost.screens ? a.cost.screens > b.cost.screens : a.name < b.name; });
    for (const Line& l : lines) {
        const bool over = maxScreens > 0.0f && l.cost.screens > maxScreens;
        bad += over;
        std::printf("COST %s %s: %.2f screens at %.2f s, %u particles, %.2f s\n", over ? "FAIL" : "ok", l.name.c_str(), static_cast<double>(l.cost.screens),
                    static_cast<double>(l.cost.worstAt), l.cost.particles, static_cast<double>(l.cost.seconds));
    }
    if (lines.empty() && !bad) { // a game without effects is fine, a name that isn't there isn't
        std::printf("COST %s no effect%s%s in %s/assets/effects\n", only.empty() ? "ok" : "FAIL", only.empty() ? "" : " ", only.c_str(), project.c_str());
        bad += !only.empty();
    }
    return bad ? 1 : 0;
}

} // namespace

int main(int argc, char** argv) {
    std::string project, file;
    std::vector<std::string> checks;
    bool checking = false, costing = false;
    float maxScreens = 0.0f;
    mkkit::CommonArgs common; // --frames, --capture, --lang, --select, --command, --palette (mkkit/AppFrame.h)
    for (int i = 1; i < argc; ++i) {
        if (checking) {
            checks.push_back(argv[i]);
            continue;
        }
        if (common.take(i, argc, argv)) continue;
        if (std::strcmp(argv[i], "--project") == 0 && i + 1 < argc) project = argv[++i];
        else if (std::strcmp(argv[i], "--file") == 0 && i + 1 < argc) file = argv[++i];
        else if (std::strcmp(argv[i], "--check") == 0) checking = true;
        else if (std::strcmp(argv[i], "--cost") == 0) costing = true;
        else if (std::strcmp(argv[i], "--max-screens") == 0 && i + 1 < argc) maxScreens = static_cast<float>(std::atof(argv[++i]));
        else if (std::strcmp(argv[i], "--version") == 0) {
            SDL_Log("MkFx %s", MKFX_VERSION);
            return 0;
        }
    }
    if (checking) return check(checks);
    if (costing) return costs(project, file, maxScreens);
    // --file with a path and no --project: the project is the folder above assets/effects
    if (project.empty() && !file.empty()) {
        const std::filesystem::path p = mkcontract::pathOf(file);
        if (p.has_parent_path() && p.parent_path().filename() == "effects" && p.parent_path().parent_path().filename() == "assets")
            project = mkcontract::utf8Of(p.parent_path().parent_path().parent_path());
    }
    mkfx::tool::App app;
    mkkit::SdlAppHooks hooks;
    hooks.start = [&](const mkkit::SdlAppHost& host) {
        app.window = host.window;
        app.renderer = host.renderer;
        app.iconFont = host.iconFont;
        app.languageOverride = common.lang;
        app.init(project, common.userDir("MkFx"));
        app.shell().commandLine(common.commands, common.palette ? common.palette->c_str() : nullptr);
        if (!file.empty()) app.select(file);
        else if (!common.select.empty()) app.select(common.select);
    };
    hooks.requestQuit = [&] { app.requestQuit(); };
    hooks.done = [&] { return app.canQuit(); };
    hooks.frame = [&](double dt) { app.frame(dt); };
    hooks.title = [&] { return app.title(); };
    hooks.stop = [&] { app.shutdown(); };
    return mkkit::runSdlApp({.title = "MkFx", .width = 1400, .height = 860, .docking = true, .layoutName = "MkFx", .iconPng = kAppIconPng, .iconPngSize = sizeof(kAppIconPng)}, common, hooks);
}

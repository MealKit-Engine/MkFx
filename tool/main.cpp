// MkFx executable: SDL3 window + SDL_Renderer + Dear ImGui (docking), through MkKit. The screen is App.
//   MkFx [--project <MealKit project folder>] [--file <effect name or .fx path>] [--lang ko|en] [--command <name>]
//        [--palette <text>] [--frames N --capture <png>]
//   MkFx --check <file.fx>...   reads each file like the engine and prints its problems (exit code 1 if any)
#include "App.h"

#include <mkcontract/Files.h>
#include <mkkit/SdlApp.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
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

} // namespace

int main(int argc, char** argv) {
    std::string project, file;
    std::vector<std::string> checks;
    bool checking = false;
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
        else if (std::strcmp(argv[i], "--version") == 0) {
            SDL_Log("MkFx %s", MKFX_VERSION);
            return 0;
        }
    }
    if (checking) return check(checks);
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

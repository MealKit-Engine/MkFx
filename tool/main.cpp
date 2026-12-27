// MkFx executable: SDL3 window + SDL_Renderer + Dear ImGui (docking), through MkKit. The screen is App.
//   MkFx [--project <MealKit project folder>] [--file <effect name or .fx path>] [--emitter <name>] [--lang ko|en] [--command <name>]
//        [--palette <text>] [--frames N --capture <png>]
//   MkFx --check <file.fx>...   reads each file like the engine and prints its problems and the values out of range (exit code 1 if any)
//   MkFx --convert <file.fx>...   writes each file again in the newest format (one that is there already stays as it is)
//   MkFx --rename <effect> <new name> --project <folder>   the .fx file and the .feedback lines that use it
//   MkFx --cost --project <folder> [--file <name>] [--max-screens <n>]   what one burst of each effect costs, heaviest first (mkfx/Sim.h
//        Cost); exit code 1 when one draws more than n screens (none given: only prints)
#include "App.h"
#include "ProjectFiles.h"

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

// The effects a file's `base` line names are beside it, or above it when it is in a folder: assets/effects/<name>.fx
mkfx::FindBase basesOf(const std::string& file) {
    std::error_code ec;
    std::filesystem::path folder = std::filesystem::absolute(mkcontract::pathOf(file), ec).parent_path();
    for (std::filesystem::path up = folder; up.has_relative_path(); up = up.parent_path())
        if (up.filename() == mkfx::kFolder && up.parent_path().filename() == "assets") {
            folder = up;
            break;
        }
    return [folder](const std::string& name, std::string& text) { return mkcontract::readFile(mkcontract::utf8Of(folder / mkcontract::pathOf(name + mkfx::kExtension)), text); };
}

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
        std::vector<mkfx::Problem> problems, outOfRange;
        const bool ok = mkfx::parse(text, fx, &problems, &outOfRange, basesOf(file));
        problems.insert(problems.end(), outOfRange.begin(), outOfRange.end());
        std::stable_sort(problems.begin(), problems.end(), [](const mkfx::Problem& a, const mkfx::Problem& b) { return a.line < b.line; });
        for (const mkfx::Problem& p : problems) std::printf("%s(%d): %s\n", file.c_str(), p.line, p.message.c_str());
        if (!ok || !problems.empty()) ++bad;
        std::printf("FX %s %s\n", ok && problems.empty() ? "ok" : "FAIL", file.c_str());
    }
    return bad ? 1 : 0;
}

int convert(const std::vector<std::string>& files) {
    int bad = 0;
    for (const std::string& file : files) {
        std::string text;
        mkfx::Effect fx;
        std::vector<mkfx::Problem> problems;
        const char* why = nullptr;
        if (!mkcontract::readFile(file, text)) why = "cannot read";
        else if (mkfx::versionOf(text) >= mkfx::kFormatVersion) {
            std::printf("CONVERT same %s\n", file.c_str());
            continue;
        } else if (!mkfx::parse(text, fx, &problems)) why = "not an effect";
        else if (!problems.empty()) why = "has lines that can't be read (see --check): not changed";
        else if (!mkcontract::writeFile(file, mkfx::write(fx))) why = "cannot write";
        if (why) ++bad;
        std::printf(why ? "CONVERT FAIL %s: %s\n" : "CONVERT ok %s\n", file.c_str(), why);
    }
    return bad ? 1 : 0;
}

int rename(const std::string& project, const std::string& from, const std::string& to) {
    const auto fail = [&](const std::string& why) {
        std::printf("RENAME FAIL %s: %s\n", from.c_str(), why.c_str());
        return 1;
    };
    if (project.empty()) return fail("--project <folder> is missing");
    if (!mkfx::validEffectName(from) || !mkfx::validEffectName(to)) return fail("a name has letters, digits, _ and - only, and / after a folder");
    if (!mkcontract::pathExists(mkcontract::joinPath(project, std::string("assets/") + mkfx::kFolder + "/" + from + mkfx::kExtension)))
        return fail("no such effect in " + project + "/assets/effects");
    if (from == to) return fail("this is its name already");
    const mkfx::tool::Renamed done = mkfx::tool::renameEffect(project, from, to);
    if (done.taken) return fail("an effect named " + to + " is there already");
    if (!done.ok) return fail("cannot change " + done.file + (done.message.empty() ? "" : ": " + done.message));
    std::printf("RENAME ok %s -> %s, %d feedback line(s), %d effect(s) that start from it\n", from.c_str(), to.c_str(), done.lines, done.effects);
    return 0;
}

int costs(const std::string& project, const std::string& only, float maxScreens) {
    struct Line {
        std::string name;
        mkfx::Cost cost;
    };
    std::vector<Line> lines;
    int bad = 0;
    for (const std::string& name : mkfx::tool::effectNames(project)) {
        if (!only.empty() && name != only) continue;
        std::string text;
        mkfx::Effect fx;
        if (!mkcontract::readFile(mkfx::tool::effectFile(project, name), text) || !mkfx::parse(text, fx, nullptr, nullptr, mkfx::tool::baseFiles(project))) {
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
    std::string project, file, emitter, renameFrom, renameTo;
    std::vector<std::string> checks;
    bool checking = false, converting = false, costing = false, renaming = false;
    float maxScreens = 0.0f;
    mkkit::CommonArgs common; // --frames, --capture, --lang, --select, --command, --palette (mkkit/AppFrame.h)
    for (int i = 1; i < argc; ++i) {
        if (checking || converting) {
            checks.push_back(argv[i]);
            continue;
        }
        if (common.take(i, argc, argv)) continue;
        if (std::strcmp(argv[i], "--project") == 0 && i + 1 < argc) project = argv[++i];
        else if (std::strcmp(argv[i], "--file") == 0 && i + 1 < argc) file = argv[++i];
        else if (std::strcmp(argv[i], "--emitter") == 0 && i + 1 < argc) emitter = argv[++i];
        else if (std::strcmp(argv[i], "--check") == 0) checking = true;
        else if (std::strcmp(argv[i], "--convert") == 0) converting = true;
        else if (std::strcmp(argv[i], "--rename") == 0) {
            if (i + 2 >= argc) {
                std::printf("RENAME FAIL: --rename <effect> <new name> --project <folder>\n");
                return 1;
            }
            renameFrom = argv[++i];
            renameTo = argv[++i];
            renaming = true;
        } else if (std::strcmp(argv[i], "--cost") == 0) costing = true;
        else if (std::strcmp(argv[i], "--max-screens") == 0 && i + 1 < argc) maxScreens = static_cast<float>(std::atof(argv[++i]));
        else if (std::strcmp(argv[i], "--version") == 0) {
            SDL_Log("MkFx %s", MKFX_VERSION);
            return 0;
        }
    }
    if (checking) return check(checks);
    if (converting) return convert(checks);
    if (renaming) return rename(project, renameFrom, renameTo);
    if (costing) return costs(project, file, maxScreens);
    // --file with a path and no --project: the project is the folder above assets/effects
    if (project.empty() && !file.empty()) {
        const std::filesystem::path p = mkcontract::pathOf(file);
        for (std::filesystem::path up = p.parent_path(); up.has_relative_path(); up = up.parent_path()) // it may be in a folder of effects/
            if (up.filename() == "effects" && up.parent_path().filename() == "assets") {
                project = mkcontract::utf8Of(up.parent_path().parent_path());
                break;
            }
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
        if (!emitter.empty()) app.selectEmitter(emitter);
    };
    hooks.requestQuit = [&] { app.requestQuit(); };
    hooks.done = [&] { return app.canQuit(); };
    hooks.frame = [&](double dt) { app.frame(dt); };
    hooks.title = [&] { return app.title(); };
    hooks.stop = [&] { app.shutdown(); };
    return mkkit::runSdlApp({.title = "MkFx", .width = 1400, .height = 860, .docking = true, .layoutName = "MkFx", .iconPng = kAppIconPng, .iconPngSize = sizeof(kAppIconPng)}, common, hooks);
}

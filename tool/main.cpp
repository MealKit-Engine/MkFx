// MkFx executable: SDL3 window + SDL_Renderer + Dear ImGui (docking), through MkKit. The screen is App.
//   MkFx [--project <MealKit project folder>] [--file <effect name or .fx path>] [--emitter <name>] [--lang <code>] [--command <name>]
//        [--palette <text>] [--frames N --capture <png>]
//        [--import <picture>]...   opens with the import of these pictures into the emitter
//   MkFx --check <file.fx>...   reads each file like the engine and prints its problems and the values out of range (exit code 1 if any)
//   MkFx --convert <file.fx>...   writes each file again in the newest format (one that is there already stays as it is)
//   MkFx --write effects/<name>.fx --from <text file> --project <folder> [--base <text file>] [--dry-run]   the whole new text of an effect, checked first
//   MkFx --undo-write effects/<name>.fx --project <folder> [--dry-run]   takes the last --write back (mkcontract/Write.h)
//   MkFx --check-files --project <folder>   what is wrong with every effect of the project, or with the ones given with --check-file effects/<name>.fx
//   MkFx --rename <effect> <new name> --project <folder>   the .fx file and the .feedback lines that use it
//   MkFx --cost --project <folder> [--file <name>] [--max-screens <n>]   what one burst of each effect costs, heaviest first (mkfx/Sim.h
//        Cost); exit code 1 when one draws more than n screens (none given: only prints)
//   MkFx --pack <out.png> [--columns <n>] [--cell <pixels>] [--black-is-clear] <picture>...   frames into one picture, row by row (a flipbook); one
//        picture: only converted. Says the columns and rows for the effect
//   MkFx --picture <out.png> --project <folder> --file <effect> [--at <s>] [--size <w>x<h>] [--behind floor|<scene or model of assets>] [--fog <density>]
//        [--overdraw]   a moment of an effect as the game's renderer draws it
//   MkFx --golden --project <folder> [--file <effect>] [--update]   compares every effect with <folder>/tests/effects/<effect>.png (--update writes
//        them); exit code 1 when one looks different. No graphics card: says SKIP and passes
#include "App.h"
#include "Pictures.h"
#include "ProjectFiles.h"
#include "Bake.h"
#include "Library.h"
#include "Transform.h"

#include "mkfx/Sim.h"

#include <mkcontract/Files.h>
#include <mkcontract/References.h>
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
    if (!done.ok) return fail(done.message);
    std::printf("RENAME ok %s -> %s, %d place(s) in other files\n", from.c_str(), to.c_str(), done.places);
    return 0;
}

int pack(const std::string& out, const std::vector<std::string>& files, const mkfx::tool::PackOptions& options) {
    mkfx::tool::Packed packed;
    std::string error;
    if (out.empty() || files.empty()) error = "--pack <out.png> <picture>...";
    else if (mkfx::tool::packFiles(files, options, packed, error) && !mkfx::tool::saveImage(out, packed.image)) error = "cannot write " + out;
    if (!error.empty()) {
        std::printf("PACK FAIL %s\n", error.c_str());
        return 1;
    }
    std::printf("PACK ok %s: %u x %u pixels, columns %u, rows %u, %u picture(s)\n", out.c_str(), packed.image.width, packed.image.height, packed.columns, packed.rows, packed.cells);
    if (const unsigned empty = packed.columns * packed.rows - packed.cells)
        std::printf("PACK note: the last %u cell(s) are empty, and a flipbook shows them too. --columns <n> with a number that fits avoids it\n", empty);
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

// --library: the names of the pictures that come with MkFx; with one of them, writes it into the project
int pictures(const std::string& project, const std::string& id) {
    if (id.empty()) {
        for (const mkfx::tool::LibraryPicture& p : mkfx::tool::libraryPictures())
            std::printf("LIBRARY %s: %s, columns %u, rows %u\n", p.id, mkfx::tool::libraryFile(p.id).c_str(), p.columns, p.rows);
        return 0;
    }
    mkfx::Effect fx;
    fx.emitters[0].texture = mkfx::tool::libraryFile(id);
    std::vector<std::string> written;
    std::string error;
    if (project.empty() || !mkfx::tool::libraryPictureOf(fx.emitters[0].texture)) error = "--library <name of the list> --project <folder>";
    else if (!mkfx::tool::addLibraryPictures(project, fx, written, error)) error = "cannot write " + error;
    if (!error.empty()) {
        std::printf("LIBRARY FAIL %s\n", error.c_str());
        return 1;
    }
    std::printf("LIBRARY ok %s%s\n", fx.emitters[0].texture.c_str(), written.empty() ? " (it is there already)" : "");
    return 0;
}

// --resize, --retime: the whole effect larger or faster, written back into its file
int change(const std::string& project, const std::string& name, float size, float speed) {
    const auto fail = [&](const std::string& why) {
        std::printf("RESIZE FAIL %s: %s\n", name.c_str(), why.c_str());
        return 1;
    };
    if (project.empty() || name.empty()) return fail("--project <folder> and --file <effect> are missing");
    if (!(size > 0.0f && speed > 0.0f)) return fail("a factor is above 0");
    std::string text;
    mkfx::Effect fx, base;
    const std::string path = mkfx::tool::effectFile(project, name);
    std::vector<mkfx::Problem> problems;
    const mkfx::FindBase find = mkfx::tool::baseFiles(project);
    if (!mkcontract::readFile(path, text) || !mkfx::parse(text, fx, &problems, nullptr, find)) return fail("cannot read it");
    if (!problems.empty()) return fail("it has lines that would be lost (see --check)");
    std::string baseText;
    const bool based = !fx.base.empty() && find(fx.base, baseText) && mkfx::parse(baseText, base, nullptr, nullptr, find);
    mkfx::tool::resize(fx, size);
    mkfx::tool::retime(fx, speed);
    if (!mkcontract::writeFile(path, mkfx::write(fx, based ? &base : nullptr))) return fail("cannot write " + path);
    std::printf("RESIZE ok %s: size x %g, speed x %g\n", name.c_str(), static_cast<double>(size), static_cast<double>(speed));
    return 0;
}

} // namespace

namespace {

// --help. Windows: these are programs without a console, and SDL_Log reaches the one they were started from
const char* const kHelp = R"HELP(Usage: MkFx [options]

Window:
  --project <folder>      open this MealKit project
  --file <effect or .fx>  open it;  --emitter <name>
  --import <picture>...   open with the import of these pictures
  --lang <code>           language of this run (en, ko, ...)
  --theme <name>          dark, light, contrast or system
  --ui-scale <percent>    size of text and controls;  --text-size <percent>
  --size <w>x<h>          window size
  --command <name>        run a command once the window is up (may repeat)
  --palette <text>        open the command palette with this text
  --frames <n>            quit after n frames;  --capture <png> saves the last one
  --click <x>,<y>, --press <key>   with --frames: input for screen checks
  --version               print the version
  --help, -h              print this

Without a window, in every tool:
  --uses <asset> --project <folder>                 where the project names it
  --rename-asset <asset> --to <new path> --project <folder> [--dry-run] [--anyway]
  --undo-rename --project <folder> [--dry-run]      takes the last rename back

Without a window:
  --check <file.fx>...    problems and values out of range
  --convert <file.fx>...  write each file in the newest format
  --write <effects/<name>.fx> --from <text file> --project <folder> [--base <text file>] [--dry-run]
                          the whole new text of a file, checked first
  --undo-write <effects/<name>.fx> --project <folder> [--dry-run]
  --check-files --project <folder>    the same check of every file, writing nothing
  --check-file <effects/<name>.fx> --project <folder>
  --rename <effect> <new name> --project <folder>
  --cost --project <folder> [--file <name>] [--max-screens <n>]
  --resize <factor> [--retime <factor>] --project <folder> --file <name>
  --pack <out.png> [--columns <n>] [--cell <pixels>] [--black-is-clear] <picture>...
  --bake <out.png> --project <folder> --file <name> [--columns <n>] [--rows <n>] [--cell <pixels>]
  --library [<name> --project <folder>]   the built-in pictures
  --picture <out.png> --project <folder> --file <effect> [--at <s>] [--size <w>x<h>]
            [--behind floor|<scene or model>] [--fog <density>] [--overdraw]
  --golden --project <folder> [--file <effect>] [--update]
)HELP";

bool printedHelp(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--help") != 0 && std::strcmp(argv[i], "-h") != 0) continue;
#ifdef _WIN32
        SDL_Log("%s", kHelp);
#else
        std::fputs(kHelp, stdout);
#endif
        return true;
    }
    return false;
}

} // namespace

int main(int argc, char** argv) {
    if (printedHelp(argc, argv)) return 0;
    if (const int code = mkcontract::runReferences(argc, argv); code >= 0) return code; // --uses, --rename-asset, --undo-rename: no window
    std::string project, file, emitter, renameFrom, renameTo;
    std::vector<std::string> checks, imports;
    bool checking = false, converting = false, costing = false, renaming = false;
    float maxScreens = 0.0f;
    bool packing = false, golden = false, update = false;
    mkfx::tool::PackOptions packOptions;
    mkfx::tool::PictureJob picture;
    mkcontract::WriteJob write;
    bool listing = false, resizing = false;
    float resizeBy = 1.0f, retimeBy = 1.0f;
    std::string library, bakeOut;
    uint32_t bakeRows = 0;
    mkkit::CommonArgs common; // --frames, --capture, --lang, --select, --command, --palette (mkkit/AppFrame.h)
    for (int i = 1; i < argc; ++i) {
        if (checking || converting) {
            checks.push_back(argv[i]);
            continue;
        }
        if (common.take(i, argc, argv) || write.take(i, argc, argv)) continue;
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
        else if (std::strcmp(argv[i], "--pack") == 0 && i + 1 < argc) packing = true, picture.out = argv[++i];
        else if (std::strcmp(argv[i], "--columns") == 0 && i + 1 < argc) packOptions.columns = static_cast<uint32_t>(std::max(std::atoi(argv[++i]), 0));
        else if (std::strcmp(argv[i], "--cell") == 0 && i + 1 < argc) packOptions.cell = static_cast<uint32_t>(std::max(std::atoi(argv[++i]), 0));
        else if (std::strcmp(argv[i], "--black-is-clear") == 0) packOptions.blackIsClear = true;
        else if (std::strcmp(argv[i], "--import") == 0 && i + 1 < argc) imports.push_back(argv[++i]);
        else if (std::strcmp(argv[i], "--picture") == 0 && i + 1 < argc) picture.out = argv[++i];
        else if (std::strcmp(argv[i], "--golden") == 0) golden = true;
        else if (std::strcmp(argv[i], "--update") == 0) update = true;
        else if (std::strcmp(argv[i], "--at") == 0 && i + 1 < argc) picture.at = static_cast<float>(std::atof(argv[++i]));
        else if (std::strcmp(argv[i], "--fog") == 0 && i + 1 < argc) picture.view.fog = static_cast<float>(std::atof(argv[++i]));
        else if (std::strcmp(argv[i], "--overdraw") == 0) picture.view.overdraw = true;
        else if (std::strcmp(argv[i], "--bake") == 0 && i + 1 < argc) bakeOut = argv[++i];
        else if (std::strcmp(argv[i], "--rows") == 0 && i + 1 < argc) bakeRows = static_cast<uint32_t>(std::max(std::atoi(argv[++i]), 0));
        else if (std::strcmp(argv[i], "--library") == 0) listing = true, library = i + 1 < argc && argv[i + 1][0] != '-' ? argv[++i] : "";
        else if (std::strcmp(argv[i], "--resize") == 0 && i + 1 < argc) resizeBy = static_cast<float>(std::atof(argv[++i])), resizing = true;
        else if (std::strcmp(argv[i], "--retime") == 0 && i + 1 < argc) retimeBy = static_cast<float>(std::atof(argv[++i])), resizing = true;
        else if (std::strcmp(argv[i], "--behind") == 0 && i + 1 < argc) {
            picture.view.file = argv[++i];
            picture.view.behind = picture.view.file == "floor" ? mkfx::tool::ViewSettings::Behind::Floor : mkfx::tool::ViewSettings::Behind::File;
        } else if (packing && argv[i][0] != '-') checks.push_back(argv[i]);
        else if (std::strcmp(argv[i], "--version") == 0) {
            SDL_Log("MkFx %s", MKFX_VERSION);
            return 0;
        }
    }
    if (write.asked()) {
        write.project = project;
        return mkcontract::runWrite(write, {{mkfx::kExtension}, [&](const std::string& text) { return mkfx::tool::writeFindings(project, write.file, text, write.check); }});
    }
    if (checking) return check(checks);
    if (converting) return convert(checks);
    if (renaming) return rename(project, renameFrom, renameTo);
    if (packing) return pack(picture.out, checks, packOptions);
    if (listing) return pictures(project, library);
    if (resizing) return change(project, file, resizeBy, retimeBy);
    if (!bakeOut.empty()) {
        mkfx::tool::BakeJob job;
        job.project = project;
        std::string text;
        if (project.empty() || file.empty() || !mkcontract::readFile(mkfx::tool::effectFile(project, file), text) ||
            !mkfx::parse(text, job.effect, nullptr, nullptr, mkfx::tool::baseFiles(project))) {
            std::printf("BAKE FAIL --project <folder> --file <effect> are needed\n");
            return 1;
        }
        if (packOptions.columns) job.columns = packOptions.columns, job.rows = packOptions.columns;
        if (bakeRows) job.rows = bakeRows;
        if (packOptions.cell) job.cell = packOptions.cell;
        return mkfx::tool::bakeToFile(job, bakeOut);
    }
    if (golden || !picture.out.empty()) {
        picture.project = project, picture.effect = file;
        if (common.width >= 16 && common.height >= 16) picture.width = static_cast<uint32_t>(std::min(common.width, 4096)), picture.height = static_cast<uint32_t>(std::min(common.height, 4096));
        return golden ? mkfx::tool::checkPictures(picture, update) : mkfx::tool::takePicture(picture);
    }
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
        if (!imports.empty()) app.importPictures(imports);
        app.showCrash(host.crashReport);
    };
    hooks.requestQuit = [&] { app.requestQuit(); };
    hooks.done = [&] { return app.canQuit(); };
    hooks.frame = [&](double dt) { app.frame(dt); };
    hooks.event = [&](const SDL_Event& event) { app.onEvent(event); };
    hooks.title = [&] { return app.title(); };
    hooks.stop = [&] { app.shutdown(); };
    return mkkit::runSdlApp({.title = "MkFx", .width = 1400, .height = 860, .docking = true, .layoutName = "MkFx", .iconPng = kAppIconPng, .iconPngSize = sizeof(kAppIconPng), .version = MKFX_VERSION}, common, hooks);
}

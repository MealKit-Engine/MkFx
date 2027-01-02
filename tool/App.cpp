#include "App.h"
#include "Templates.h"
#include "EditNames.h"
#include "ProjectFiles.h"
#include "mkfx/Presets.h"
#include "Strings.h"

#include <mkcontract/Files.h>
#include <mkcontract/User.h>
#include <mkkit/Style.h>
#include <mkkit/Controls.h>
#include <mkkit/Crash.h>
#include <mkkit/CrashNotice.h>
#include <mkkit/Dialogs.h>
#include <mkkit/StatusBar.h>
#include <mkkit/Form.h>
#include <mkkit/FuzzyMatch.h>
#include <mkkit/HistoryPanel.h>
#include <mkkit/Language.h>

#include <imgui.h>
#include <imgui_internal.h> // DockBuilder

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <utility>

namespace mkfx::tool {
namespace form = mktool::form;
namespace fs = std::filesystem;
namespace {

// Glyphs from engine docs/TOOL_DESIGN.md section 2 (Fluent UI System Icons, names in comments)
constexpr const char* kIconAdd = "\xEF\x84\x89";        // add
constexpr const char* kIconCopy = "\xEF\x8C\xAB";       // copy: duplicate
constexpr const char* kIconPlay = "\xEF\x98\x85";       // play
constexpr const char* kIconCancel = "\xEF\x8D\xA9"; // dismiss
constexpr const char* kIconRename = "\xEF\x8F\x9D"; // edit
constexpr const char* kIconDelete = "\xEF\x8D\x8C"; // delete
constexpr const char* kIconSave = "\xEF\x99\xBF"; // save
constexpr const char* kIconEffects = "\xEF\x9E\xAE";    // text_bullet_list_tree: Effects (list)

long long writeTime(const std::string& path) {
    std::error_code ec;
    const auto t = fs::last_write_time(mkcontract::pathOf(path), ec);
    return ec ? 0 : static_cast<long long>(t.time_since_epoch().count());
}

} // namespace

void App::init(const std::string& project, const std::string& userDir) {
    mkkit::loadLanguage();
    if (!languageOverride.empty()) setLanguage(languageOverride);
    m_userDir = userDir;
    buildCommands();
    m_icons.setRenderer(renderer);
    m_picker.icon = [this](const mkcontract::ProjectInfo& p) { return m_icons.get(p); };
    m_picker.iconFont = iconFont;
    m_picker.self = "MkFx";
    m_thumbnails.decode = [](const std::string& file, mkkit::Pixels& out) {
        Image image;
        std::string error;
        if (!loadImage(file, image, error)) return false;
        out.width = static_cast<int>(image.width), out.height = static_cast<int>(image.height);
        out.rgba = std::move(image.rgba);
        return true;
    };
    for (mkkit::AssetPicker* picker : {&m_assets, &m_textures, &m_models}) {
        picker->iconFont = iconFont;
        picker->thumbnail = [this](const std::string& file, ImVec2& size) {
            return mkkit::hasExtension(file, {std::begin(kImageKinds), std::end(kImageKinds)}) ? m_thumbnails.get(file, &size) : ImTextureRef();
        };
    }
    m_assets.extensions = {".png", ".glb", ".gltf", ".fx"};
    m_textures.extensions = {".png"};
    m_models.extensions = {".glb", ".gltf"};
    m_assets.menu = [this](const mkkit::AssetFile& f) { m_assetRename.menuItems(m_project, f.path, iconFont); };
    m_picker.launch = [this](const std::string& name, const std::vector<std::string>& args) {
        std::string error;
        if (!mkkit::launch(args, error)) m_notices.add(trf("Cannot start %s: %s", name.c_str(), error.c_str()), true);
    };
    std::string folder = project;
    if (folder.empty() && !userDir.empty()) folder = mkcontract::readKey(userDir + "MkFx.txt", "project");
    if (folder.empty()) { // started inside a project
        std::error_code ec;
        if (fs::is_directory(fs::current_path(ec) / "assets" / "effects", ec)) folder = mkcontract::utf8Of(fs::current_path(ec));
    }
    if (!folder.empty()) openProject(folder);
}

void App::buildCommands() {
    const auto has = [this] { return current() != nullptr; };
    const auto open = [this] { return !m_project.empty(); };
    using namespace mkkit::keys;
    m_shell.help = {.page = "manual/effects.html", .section = {}, .panels = {}, .about = "MkFx " MKFX_VERSION};
    m_shell.setup(&tr, m_userDir, iconFont, {
        {.name = trn("Open project folder"), .chord = kOpen,
         .run = [this] { browse(); },
         .section = trn("File")},
        {.name = trn("Save"), .chord = kSave, .enabled = [this] { return current() && current()->dirty(); },
         .run = [this] { save(*current()); }, .flags = mkkit::kWhileTyping},
        {.name = trn("Save all"), .chord = ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S, .enabled = [this] { return anyDirty(); },
         .run = [this] { saveAll(); }, .flags = mkkit::kWhileTyping},
        {.name = trn("Reload from disk"), .enabled = has,
         .run = [this] {
             Doc* d = current();
             if (!d->onDisk) return;
             beforeEdit();
             readDoc(*d);
             m_notices.add(trf("Reloaded %s", d->name.c_str()));
         }},
        {.name = trn("Quit"), .run = [this] { requestQuit(); }},
        {.name = trn("Undo"), .chord = kUndo, .enabled = [this] { return m_history.canStep(true); }, .run = [this] { undo(false); },
         .section = trn("Edit"), .flags = mkkit::kRepeat},
        {.name = trn("Redo"), .chord = kRedo, .chord2 = kRedoAlt, .enabled = [this] { return m_history.canStep(false); },
         .run = [this] { undo(true); }, .flags = mkkit::kRepeat},
        {.name = trn("New effect"), .chord = kNew, .enabled = open, .run = [this] { askName(NameFor::New); }},
        {.name = trn("Duplicate effect"), .chord = kDuplicate, .enabled = has, .run = [this] { askName(NameFor::Duplicate); }},
        {.name = trn("Rename effect"), .chord = kRename, .enabled = has, .run = [this] { askName(NameFor::Rename); },
         .keysApply = [this] { return m_listFocused; }},
        {.name = trn("Undo asset rename"), .enabled = [this] { return !m_project.empty() && !anyDirty(); }, .run = [this] { undoAssetRename(); }},
        {.name = trn("Delete effect"), .chord = kDelete, .enabled = has,
         .run = [this] {
             m_uses = countProjectUses(m_project, current()->name);
             m_derived = static_cast<int>(std::count_if(m_docs.begin(), m_docs.end(), [&](const Doc& d) { return d.fx.base == current()->name; }));
             m_deleteOpen = true;
         },
         .keysApply = [this] { return m_listFocused; }},
        {.name = trn("Copy emitter"), .chord = ImGuiMod_Ctrl | ImGuiKey_C, .enabled = [this] { return current() && !current()->fx.emitters.empty(); }, .run = [this] { copyEmitter(); },
         .keysApply = [this] { return !m_graphFocused; }},
        {.name = trn("Paste emitters"), .chord = ImGuiMod_Ctrl | ImGuiKey_V, .enabled = has, .run = [this] { pasteEmitter(); }, .flags = mkkit::kRepeat,
         .keysApply = [this] { return !m_graphFocused; }},
        {.name = trn("Copy nodes"), .chord = ImGuiMod_Ctrl | ImGuiKey_C, .enabled = [this] { return !m_graph.selected().empty(); }, .run = [this] { copyGraphNodes(); },
         .keysApply = [this] { return m_graphFocused; }},
        {.name = trn("Paste nodes"), .chord = ImGuiMod_Ctrl | ImGuiKey_V, .enabled = [this] { return current() && !current()->fx.emitters.empty(); },
         .run = [this] {
             if (const char* text = ImGui::GetClipboardText()) pasteGraphNodes(text);
         },
         .flags = mkkit::kRepeat, .keysApply = [this] { return m_graphFocused; }},
        {.name = trn("Resize or retime"), .enabled = has, .run = [this] { m_transformOpen = true, m_size = m_speed = 1.0f; }},
        {.name = trn("Save as preset"), .enabled = [this] { return current() && !m_userDir.empty(); }, .run = [this] { askName(NameFor::Preset); }},
        {.name = trn("Search"), .chord = kFind,
         .run = [this] {
             m_shell.dock.show("Effects");
             m_focusSearch = true;
         },
         .flags = mkkit::kWhileTyping},
        {.name = trn("Play"), .chord = ImGuiKey_F5, .chord2 = ImGuiKey_Space, .enabled = has, .run = [this] { play(); }, .section = trn("Preview")},
        {.name = trn("Clear particles"), .chord = ImGuiKey_Escape, .run = [this] { clearPreview(); },
         .keysApply = [] { return !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId); }},
        {.name = trn("Pause"), .chord = ImGuiKey_P, .run = [this] { m_paused = !m_paused; }},
        {.name = trn("Compare with A"), .chord = ImGuiKey_B, .enabled = has, .run = [this] { m_showA = !m_showA; }},
        {.name = trn("Keep this as A"), .enabled = has,
         .run = [this] {
             m_keptA.insert_or_assign(current()->name, current()->fx);
             m_showA = false;
             m_notices.add(tr("Kept as A: Compare with A shows it again"));
         }},
        {.name = trn("Go back to A"), .enabled = has,
         .run = [this] {
             const auto kept = m_keptA.find(current()->name);
             beforeEdit();
             current()->fx = kept != m_keptA.end() ? kept->second : current()->saved;
             m_showA = false;
         }},
        {.name = trn("Show edits in the game"), .run = [this] { m_live = !m_live; }},
        {.name = trn("Play in the game"), .chord = ImGuiMod_Ctrl | ImGuiKey_F5, .enabled = [this] { return current() && m_livePreview.report().games > 0; },
         .run = [this] { m_livePreview.post("effects/play?name=" + current()->name); }},
        {.name = trn("Repeat bursts"), .chord = ImGuiKey_L, .run = [this] { m_loop = !m_loop; }},
        {.name = trn("Guides"), .run = [this] { m_guides = !m_guides; }},
        {.name = trn("Grid"), .chord = ImGuiKey_G, .run = [this] { m_grid = !m_grid; }},
        {.name = trn("Overdraw"), .chord = ImGuiKey_O, .enabled = [this] { return m_view.ready() && !m_simple; }, .run = [this] { m_overdraw = !m_overdraw; }},
        {.name = trn("Play the reaction"), .chord = ImGuiKey_R, .run = [this] { m_reactionOn = !m_reactionOn, m_reacting.clear(), m_sound.stop(); }},
        {.name = trn("Sound"), .chord = ImGuiKey_M, .run = [this] { m_soundOn = !m_soundOn, m_sound.stop(); }},
        {.name = trn("Import pictures"), .enabled = [this] { return current() && !current()->fx.emitters.empty(); }, .run = [this] { browsePictures(); }, .section = trn("File")},
        {.name = trn("Bake to flipbook"), .enabled = [this] { return current() && !m_project.empty(); }, .run = [this] { askBake(); }, .section = trn("File")},
        {.name = trn("Reset camera"), .chord = ImGuiKey_Home,
         .run = [this] {
             m_yaw = 0.6f;
             m_pitch = 0.35f;
             m_distance = 6.0f;
             m_pan = {};
             moveEffect({-m_at.x, -m_at.y, -m_at.z});
         }},
        {.name = trn("Frame selected"), .chord = ImGuiKey_F, .enabled = [this] { return current() && !current()->fx.emitters.empty(); }, .run = [this] { frameSelected(); }},
        {.name = trn("Effects"), .run = [this] { m_shell.dock.show("Effects"); }, .section = trn("View")},
        {.name = trn("Assets"), .run = [this] { m_shell.dock.show("Assets"); }},
        {.name = trn("Preview"), .run = [this] { m_shell.dock.show("Preview"); }},
        {.name = trn("Effect"), .run = [this] { m_shell.dock.show("Effect"); }},
        {.name = trn("Timeline"), .run = [this] { m_shell.dock.show("Timeline"); }},
        {.name = trn("Graph"), .run = [this] { showGraph(); }},
        {.name = trn("History"), .run = [this] { m_shell.dock.show("History"); }},
        {.name = trn("Reset layout"), .run = [this] { m_resetLayout = true; }},
    });
    m_shell.shortcuts.fixedTitle = trn("Preview");
    m_shell.shortcuts.fixed = {{trn("Turn the camera"), trn("Left or right drag")}, {trn("Zoom"), trn("Mouse wheel")}};
}

// ---------------------------------------------------------------- Files

std::string App::effectPath(const std::string& name) const { return mkcontract::joinPath(m_folder, name + kExtension); }

void App::browse() { m_folderDialog.openFolder(window, m_project); }

void App::takePick(mkkit::ProjectPick pick) {
    if (pick == mkkit::ProjectPick::Browse) browse();
    if (pick == mkkit::ProjectPick::Open) requestProject(m_picker.directory());
}

void App::requestProject(const std::string& folder) {
    if (anyDirty()) m_nextProject = folder; // drawUnsavedDialog
    else openProject(folder);
}

bool App::openProject(const std::string& folder) {
    std::error_code ec;
    const fs::path root = mkcontract::pathOf(folder);
    if (!fs::is_directory(root / "assets", ec)) {
        if (fs::is_directory(root, ec)) m_startHere = folder; // a new folder: ask before writing in it
        else m_notices.add(trf("%s has no assets folder (not a MealKit project)", folder.c_str()), true);
        return false;
    }
    m_project = mkcontract::normalizeDirectory(folder);
    mkkit::crashInfo("project", m_project);
    mkcontract::readProject(m_project, m_info); // without mealkit.project the folder's name is shown
    m_folder = mkcontract::utf8Of(root / "assets" / kFolder);
    m_docs.clear();
    m_history.clear();
    m_selected = -1;
    m_sim.clear();
    m_shapes.setProject(m_project);
    m_view.setProject(m_project);
    m_sound.setProject(m_project);
    m_reacting.clear();
    m_reactionsOf.clear();
    m_behind = ViewSettings::Behind::Nothing, m_behindFile.clear();
    clearPictures();
    scan();
    if (!m_docs.empty()) m_selected = 0;
    m_recovery.open(m_userDir, m_project);
    if (!m_userDir.empty()) { // not in a --frames run
        mkcontract::writeKey(m_userDir + "MkFx.txt", "project", m_project); // the next start's
        if (m_info.valid) mkcontract::addRecentProject(m_project);          // the suite's list: the editor and the Manager show it too
    }
    return true;
}

void App::readDoc(Doc& doc) {
    std::string text;
    const std::string path = effectPath(doc.name);
    doc.problems.clear();
    doc.saved = Effect{};
    doc.onDisk = mkcontract::readFile(path, text);
    if (doc.onDisk) {
        if (!parse(text, doc.saved, &doc.problems, nullptr, baseFiles(m_project))) doc.saved = Effect{};
        doc.time = writeTime(path);
    }
    doc.savedBase.reset();
    if (Effect base; !doc.saved.base.empty() && mkcontract::readFile(effectPath(doc.saved.base), text) && parse(text, base, nullptr, nullptr, baseFiles(m_project)))
        doc.savedBase = standalone(base);
    doc.fx = doc.saved;
    doc.base = doc.savedBase;
}

void App::scan() {
    const std::vector<std::string> names = effectNames(m_project);
    const std::string selectedName = current() ? current()->name : std::string();
    std::vector<Doc> docs;
    for (const std::string& name : names) {
        const auto old = std::find_if(m_docs.begin(), m_docs.end(), [&](const Doc& d) { return d.name == name; });
        if (old != m_docs.end() && old->dirty()) {
            docs.push_back(*old);
            continue;
        }
        Doc d;
        d.name = name;
        readDoc(d);
        docs.push_back(std::move(d));
    }
    for (const Doc& d : m_docs) // new effects not saved yet stay
        if (!d.onDisk && std::none_of(docs.begin(), docs.end(), [&](const Doc& x) { return x.name == d.name; })) docs.push_back(d);
    m_docs = std::move(docs);
    m_selected = -1;
    for (int i = 0; i < static_cast<int>(m_docs.size()); ++i)
        if (m_docs[static_cast<size_t>(i)].name == selectedName) m_selected = i;
    m_previewOf = -1;
}

void App::pollFiles(double dt) {
    if (m_folder.empty()) return;
    m_pollTimer += dt;
    if (m_pollTimer < 1.0) return;
    m_pollTimer = 0.0;
    std::vector<std::string> known;
    for (const Doc& d : m_docs)
        if (d.onDisk) known.push_back(d.name);
    std::sort(known.begin(), known.end());
    const bool listChanged = known != effectNames(m_project);
    if (listChanged) {
        scan();
        return;
    }
    for (Doc& d : m_docs) {
        if (!d.onDisk) continue;
        const long long t = writeTime(effectPath(d.name));
        if (t == d.time) continue;
        if (d.dirty()) {
            d.time = t; // say it once
            m_notices.warn(trf("%s changed on disk; your unsaved edits are kept (Reload from disk to take the file)", d.name.c_str()));
        } else {
            readDoc(d);
            m_notices.add(trf("%s changed on disk and was reloaded", d.name.c_str()));
        }
    }
}

bool App::save(Doc& doc) {
    std::error_code ec;
    const std::string path = effectPath(doc.name);
    fs::create_directories(mkcontract::pathOf(path).parent_path(), ec);
    if (!mkcontract::writeFile(path, textOf(doc))) {
        m_notices.add(trf("Cannot write %s", path.c_str()), true);
        return false;
    }
    doc.saved = doc.fx;
    doc.savedBase = doc.base;
    doc.onDisk = true;
    doc.problems.clear();
    doc.time = writeTime(path);
    m_notices.add(trf("Saved %s", (std::string("assets/effects/") + doc.name + kExtension).c_str()));
    return true;
}

bool App::saveAll() {
    bool ok = true;
    for (Doc& d : m_docs)
        if (d.dirty()) ok = save(d) && ok;
    return ok;
}

bool App::anyDirty() const {
    return std::any_of(m_docs.begin(), m_docs.end(), [](const Doc& d) { return d.dirty(); });
}

void App::select(const std::string& name) {
    std::string n = name;
    const fs::path p = mkcontract::pathOf(name);
    if (p.has_extension() && p.extension() == kExtension) { // a path to one, or its name with the extension
        std::error_code ec;
        const fs::path in = fs::absolute(p, ec).lexically_relative(mkcontract::pathOf(m_folder));
        fs::path of = !in.empty() && *in.begin() != ".." ? in : p;
        n = mkcontract::utf8Of(of.replace_extension());
        std::replace(n.begin(), n.end(), '\\', '/');
    }
    for (int i = 0; i < static_cast<int>(m_docs.size()); ++i)
        if (m_docs[static_cast<size_t>(i)].name == n) {
            m_selected = i;
            play();
            return;
        }
    m_notices.add(trf("No effect named %s", n.c_str()), true);
}

void App::selectEmitter(const std::string& name) {
    const Doc* d = current();
    if (!d) return;
    m_emitterOf = d->name;
    for (int i = 0; i < static_cast<int>(d->fx.emitters.size()); ++i)
        if (d->fx.emitters[static_cast<size_t>(i)].name == name) m_emitter = i;
}

void App::selectName(const std::string& name) {
    for (int i = 0; i < static_cast<int>(m_docs.size()); ++i)
        if (m_docs[static_cast<size_t>(i)].name == name) m_selected = i;
}

// base, or base2, base3 ... when an effect has it
std::string App::freeName(const std::string& base) const {
    std::string name = base;
    for (int i = 2; std::any_of(m_docs.begin(), m_docs.end(), [&](const Doc& d) { return d.name == name; }); ++i) name = base + std::to_string(i);
    return name;
}

void App::askName(NameFor what) {
    if (what != NameFor::New && !current()) return;
    m_nameOpen = true;
    m_nameFocus = true;
    m_nameFor = what;
    m_maybeUses = 0;
    m_uses = what == NameFor::Rename && current()->onDisk ? countProjectUses(m_project, current()->name, &m_maybeUses) : 0;
    if (what == NameFor::New) loadPresets();
    m_preset = 0;
    m_presetSearch[0] = 0, m_presetCategory = 0, m_liveKey.clear();
    std::string name = what == NameFor::New ? builtinPresets()[0].id : current()->name;
    if (what == NameFor::Preset) name = name.substr(name.rfind('/') + 1); // npos + 1: all of it
    else if (what != NameFor::Rename) name = freeName(name);
    m_offered = name;
    std::snprintf(m_name, sizeof(m_name), "%s", name.c_str());
}

void App::applyName(const std::string& name) {
    const auto sortDocs = [this] { std::sort(m_docs.begin(), m_docs.end(), [](const Doc& x, const Doc& y) { return x.name < y.name; }); };
    if (m_nameFor == NameFor::Rename) {
        Doc* d = current();
        if (!d || d->name == name) return;
        const std::string from = d->name;
        if (std::any_of(m_docs.begin(), m_docs.end(), [&](const Doc& x) { return x.fx.base == from && x.dirty(); })) { // its file is changed too
            m_notices.add(tr("Save the effects that start from it first."), true);
            return;
        }
        const Renamed done = renameEffect(m_project, from, name);
        if (!done.ok) {
            m_notices.add(done.taken ? std::string(tr("An effect has this name."))
                                     : trf("Cannot rename %s: %s", from.c_str(), done.message.c_str()),
                          true);
            return;
        }
        d->name = name;
        for (Doc& x : m_docs)
            if (x.fx.base == from) {
                x.fx.base = x.saved.base = name;
                x.time = writeTime(effectPath(x.name));
            }
        m_history.clear(); // the steps before know the file by its old name
        sortDocs();
        selectName(name);
        m_previewOf = m_selected; // the same effect: its particles go on
        m_notices.add(done.places ? trf("Renamed %s to %s, also in %d place(s) of the project", from.c_str(), name.c_str(), done.places)
                                  : trf("Renamed %s to %s", from.c_str(), name.c_str()));
        return;
    }
    if (m_nameFor == NameFor::Preset) {
        const fs::path folder = mkcontract::pathOf(m_userDir) / "presets";
        std::error_code ec;
        fs::create_directories(folder, ec);
        const std::string path = mkcontract::utf8Of(folder / mkcontract::pathOf(name + kExtension));
        const bool ok = mkcontract::writeFile(path, write(standalone(current()->fx)));
        m_notices.add(ok ? trf("Saved the preset %s: New effect offers it, in every project", name.c_str()) : trf("Cannot write %s", path.c_str()), !ok);
        return;
    }
    beforeEdit();
    Doc doc;
    doc.name = name;
    if (m_nameFor == NameFor::Duplicate && current()) doc.fx = current()->fx, doc.base = current()->base;
    if (m_nameFor == NameFor::New) {
        const size_t preset = static_cast<size_t>(m_preset), own = preset - std::min(preset, builtinPresets().size());
        doc.fx = preset < builtinPresets().size() ? builtinPresets()[preset].fx : m_ownPresets[own].second;
        addPictures(doc.fx);
    }
    m_docs.push_back(doc);
    sortDocs();
    selectName(name);
    m_notices.add(trf("Added %s (save to write the file)", name.c_str()));
    play();
}

void App::deleteEffect() {
    Doc* d = current();
    if (!d) return;
    const std::string name = d->name;
    if (d->onDisk) {
        std::error_code ec;
        if (!fs::remove(mkcontract::pathOf(effectPath(name)), ec) && ec) {
            m_notices.add(trf("Cannot delete %s: %s", name.c_str(), ec.message().c_str()), true);
            return;
        }
    }
    beforeEdit(); // undo brings it back as an effect that isn't saved (App::undo)
    m_docs.erase(m_docs.begin() + m_selected);
    m_selected = std::min(m_selected, static_cast<int>(m_docs.size()) - 1);
    m_previewOf = -1;
    m_sim.clear();
    m_notices.add(trf("Deleted %s (Undo brings it back)", name.c_str()));
}

void App::undo(bool redo) {
    std::string name = current() ? current()->name : std::string();
    const std::vector<Doc> before = m_docs;
    if (!m_history.step(!redo, m_docs)) return;
    for (const Doc& d : m_docs) // an effect that came back is what the step was about
        if (std::none_of(before.begin(), before.end(), [&](const Doc& b) { return b.name == d.name; })) name = d.name;
    // A step can cross a delete or a save: what is on disk is asked, not remembered
    keepFileState(m_docs, before);
    std::error_code ec;
    for (Doc& d : m_docs) d.onDisk = fs::is_regular_file(mkcontract::pathOf(effectPath(d.name)), ec);
    m_selected = -1;
    selectName(name);
    if (m_selected < 0 && !m_docs.empty()) m_selected = 0;
}

void App::drawHistory() {
    const auto names = [this] { return m_history.names(m_docs, editName); };
    for (int n = mkkit::historyPanel(m_shell.dock, "Effects", m_history.steps(true), names); n != 0; n += n < 0 ? 1 : -1) undo(n > 0);
}

void App::showCrash(const std::string& report) { mkkit::crashNotice(m_notices, "MkFx", report); }

void App::noteEdit(bool changed, std::vector<Doc>&& before) {
    if (changed && !m_editOpen) { // the state before its first change
        m_history.push(std::move(before));
        m_editOpen = true;
    }
    if (!changed && !ImGui::IsAnyItemActive()) m_editOpen = false;
}

void App::copyEmitter() {
    const Doc* d = current();
    if (!d || m_emitter >= static_cast<int>(d->fx.emitters.size())) return;
    const std::vector<size_t> picked = selectedEmitters(d->fx);
    ImGui::SetClipboardText(copyEmitters(d->fx, picked).c_str());
    std::string names;
    for (const size_t i : picked) names += (names.empty() ? "" : ", ") + d->fx.emitters[i].name;
    m_notices.add(trf("Copied %s: paste it into any effect", names.c_str()));
}

void App::pasteEmitter() {
    Doc* d = current();
    const char* text = ImGui::GetClipboardText();
    if (!d || !text) return;
    std::vector<Doc> before = m_docs;
    const int first = pasteEmitters(d->fx, text, d->fx.emitters.empty() ? 0 : static_cast<size_t>(m_emitter) + 1);
    if (first < 0) {
        m_notices.warn(tr("There is no emitter in the clipboard."));
        return;
    }
    m_history.push(std::move(before));
    m_emitter = first;
    m_emitterOf = d->name;
}

void App::loadPresets() {
    m_ownPresets.clear();
    if (m_userDir.empty()) return;
    std::error_code ec;
    for (fs::directory_iterator it(mkcontract::pathOf(m_userDir) / "presets", ec), end; !ec && it != end; it.increment(ec)) {
        std::string text;
        Effect fx;
        if (it->path().extension() == kExtension && mkcontract::readFile(mkcontract::utf8Of(it->path()), text) && parse(text, fx))
            m_ownPresets.emplace_back(mkcontract::utf8Of(it->path().stem()), std::move(fx));
    }
    std::sort(m_ownPresets.begin(), m_ownPresets.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
}

// Unsaved effects go to the running games of the project, whole, so that they don't need a base that isn't saved either
void App::updateLive() {
    if (m_userDir.empty()) return; // a --frames run stays out of running games
    mkcontract::live::Preview::Texts texts;
    if (m_live)
        for (const Doc& d : m_docs)
            if (d.dirty()) texts.emplace(std::string(kFolder) + "/" + d.name + kExtension, write(standalone(d.fx)));
    m_livePreview.want(m_project, std::move(texts));
}

std::string App::title() const {
    std::string t = "MkFx";
    const Doc* d = m_selected >= 0 && m_selected < static_cast<int>(m_docs.size()) ? &m_docs[static_cast<size_t>(m_selected)] : nullptr;
    if (d) t = d->name + (d->dirty() ? " *" : "") + " - " + t;
    if (!m_project.empty()) t += " - " + (m_info.valid ? m_info.name : mkcontract::utf8Of(mkcontract::pathOf(m_project).filename()));
    return t;
}

void App::shutdown() {
    m_livePreview.stop(); // the games go back to their files
    m_recovery.close();
    for (auto& [step, texture] : m_discs) SDL_DestroyTexture(texture);
    m_discs.clear();
    clearPictures();
    for (auto& [id, texture] : m_libraryThumbs)
        if (texture) SDL_DestroyTexture(texture);
    m_libraryThumbs.clear();
    for (SDL_Texture** t : {&m_picture, &m_packedTexture})
        if (*t) SDL_DestroyTexture(std::exchange(*t, nullptr));
    m_sound.stop();
    m_view.shutdown();
    m_icons.clear();
}

// ---------------------------------------------------------------- Screen

void App::frame(double dt) {
    if (languageOverride.empty()) mkkit::followLanguage();
    if (std::string folder; m_folderDialog.take(folder)) requestProject(folder);
    if (std::vector<std::string> files; m_pictureDialog.take(files)) importPictures(std::move(files));
    for (mkkit::FileDialog* dialog : {&m_folderDialog, &m_pictureDialog})
        if (const std::string why = dialog->takeProblem(); !why.empty()) m_notices.add(trf("Cannot open the file dialog: %s", why.c_str()), true);
    m_assets.project = m_project;
    pollFiles(dt);
    m_shell.frame(
        [this](const char* query, const mkkit::Palette::Add& add) {
            for (int i = 0; i < static_cast<int>(m_docs.size()); ++i) {
                const std::string& name = m_docs[static_cast<size_t>(i)].name;
                add(name, tr("Effect"), [this, i] {
                    m_selected = i;
                    play();
                }, mkkit::fuzzyScore(name, query));
            }
        },
        m_nameOpen || m_deleteOpen || m_importOpen);
    drawMenu();
    if (m_project.empty()) {
        drawStart();
        drawUnsavedDialog(); // a quit
        drawStartHereDialog();
        drawToasts();
        return;
    }
    drawStatusBar();
    const ImGuiID dockspace = m_shell.dock.overViewport(0, ImGuiDockNodeFlags_PassthruCentralNode);
    if (!m_layoutDone || m_resetLayout) layoutDocks(dockspace);
    drawList();
    drawPreview(dt);
    drawTimeline();
    drawGraph();
    drawInspector();
    drawHistory();
    drawAssets();
    followBases(m_docs); // an effect shows the edits of the one it starts from
    updateLive();
    drawNameDialog();
    drawAssetRename();
    drawDeleteDialog();
    drawImportDialog();
    drawTransformDialog();
    drawBakeDialog();
    keepUnsaved(dt);
    drawStartHereDialog();
    drawUnsavedDialog();
    drawToasts();
}

void App::drawToasts() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float gap = 12.0f * form::dpi();
    m_notices.drawToast(ImVec2(vp->WorkPos.x + vp->WorkSize.x - gap, vp->WorkPos.y + vp->WorkSize.y - gap), iconFont);
}

void App::layoutDocks(unsigned dockspace) {
    m_layoutDone = true;
    if (!std::exchange(m_resetLayout, false) && ImGui::DockBuilderGetNode(dockspace) && ImGui::DockBuilderGetNode(dockspace)->IsSplitNode() &&
        ImGui::FindWindowSettingsByID(ImHashStr("###Effects")))
        return; // imgui.ini has a layout
    m_shell.dock.reset(); // a maximized panel goes back into the new layout
    m_shell.dock.openAll();
    ImGui::DockBuilderRemoveNode(dockspace);
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);
    ImGuiID rest = dockspace;
    const ImGuiID left = ImGui::DockBuilderSplitNode(rest, ImGuiDir_Left, 0.18f, nullptr, &rest);
    const ImGuiID right = ImGui::DockBuilderSplitNode(rest, ImGuiDir_Right, 0.34f, nullptr, &rest);
    ImGui::DockBuilderDockWindow("###Effects", left);
    ImGui::DockBuilderDockWindow("###Assets", left);
    ImGui::DockBuilderDockWindow("###History", left);
    const ImGuiID below = ImGui::DockBuilderSplitNode(rest, ImGuiDir_Down, 0.24f, nullptr, &rest);
    ImGui::DockBuilderDockWindow("###Preview", rest);
    ImGui::DockBuilderDockWindow("###Timeline", below);
    ImGui::DockBuilderDockWindow("###Graph", below);
    ImGui::DockBuilderDockWindow("###Effect", right);
    ImGui::DockBuilderFinish(dockspace);
}

std::string App::panelTitle(const char* glyph, const char* name) const {
    return mkkit::panelTitle(iconFont ? glyph : nullptr, tr(name), name);
}

void App::drawMenu() {
    if (!ImGui::BeginMainMenuBar()) return;
    mkkit::Commands& c = m_shell.commands;
    if (ImGui::BeginMenu(tr("File"))) {
        for (const char* name : {"Open project folder", "Save", "Save all", "Reload from disk", "Import pictures", "Bake to flipbook", "Quit"}) c.menuItem(name);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(tr("Edit"))) {
        for (const char* name : {"Undo", "Redo", "New effect", "Duplicate effect", "Rename effect", "Undo asset rename", "Delete effect", "Copy emitter", "Paste emitters", "Copy nodes", "Paste nodes", "Resize or retime", "Save as preset", "Search"}) c.menuItem(name);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(tr("Preview"))) {
        c.menuItem("Play");
        c.menuItem("Clear particles");
        c.menuItem("Pause", m_paused);
        c.menuItem("Repeat bursts", m_loop);
        ImGui::Separator();
        c.menuItem("Compare with A", m_showA);
        c.menuItem("Keep this as A");
        c.menuItem("Go back to A");
        ImGui::Separator();
        c.menuItem("Show edits in the game", m_live);
        c.menuItem("Play in the game");
        ImGui::Separator();
        c.menuItem("Play the reaction", m_reactionOn);
        c.menuItem("Sound", m_soundOn);
        ImGui::Separator();
        c.menuItem("Guides", m_guides);
        c.menuItem("Grid", m_grid);
        c.menuItem("Overdraw", m_overdraw);
        c.menuItem("Frame selected");
        c.menuItem("Reset camera");
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(tr("View"))) {
        c.menuItem("Command Palette");
        c.menuItem("Keyboard Shortcuts");
        ImGui::Separator();
        m_shell.panelItems({"Effects", "Assets", "Preview", "Timeline", "Graph", "Effect", "History"});
        ImGui::Separator();
        c.menuItem("Maximize Panel", m_shell.dock.maximized());
        c.menuItem("Reset layout");
        m_shell.viewItems();
        ImGui::EndMenu();
    }
    m_shell.helpMenu();
    if (!m_project.empty()) takePick(m_picker.menu(m_info, ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x));
    const mkkit::LanguagePick pick = mkkit::languageButton(iconFont, tr("Language"));
    if (pick != mkkit::LanguagePick::None) languageOverride.clear();
    if (pick == mkkit::LanguagePick::NotSaved) m_notices.add(tr("Cannot save the language"), true);
    ImGui::EndMainMenuBar();
}

void App::drawStart() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    if (ImGui::Begin("##startscreen", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove |
                                                    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus))
        takePick(m_picker.startScreen("MkFx", tr("Make particle effects and see them the way the game draws them. Open a project to start.")));
    ImGui::End();
}

void App::drawStatusBar() {
    int dirty = 0, problems = 0;
    for (const Doc& d : m_docs) {
        dirty += d.dirty() ? 1 : 0;
        problems += static_cast<int>(d.problems.size());
    }
    const Doc* d = current();
    mkkit::StatusItem bad = mkkit::problemsStatus(problems, [this] { // the next effect with lines the game ignores
        const int count = static_cast<int>(m_docs.size());
        for (int i = 1; i <= count; ++i) {
            const int at = (m_selected + i + count) % count;
            if (m_docs[static_cast<size_t>(at)].problems.empty()) continue;
            m_selected = at;
            play();
            return;
        }
    });
    bad.tooltip = tr("Lines the game ignores. Click for the next effect that has some.");
    mkkit::StatusItem cost;
    if (d) {
        if (!m_costOf || !(*m_costOf == d->fx)) { // only after an edit: it runs a whole burst
            m_costOf = d->fx;
            m_cost = measureCost(d->fx);
        }
        cost.text = trf("Peak: %u particles, %.2f screens", m_cost.particles, static_cast<double>(m_cost.screens));
        if (m_cost.screens > kHeavyScreens) cost.color = mkkit::warning();
        cost.tooltip = trf("How much the effect draws over itself at its worst moment, seen from %.0f m: 1 screen is every pixel once. Above %.0f it can slow the game down; fewer or smaller particles help.",
                           static_cast<double>(kCostDistance), static_cast<double>(kHeavyScreens));
    }
    mkkit::StatusItem live;
    if (const mkcontract::live::Preview::Report r = m_livePreview.report(); r.games + r.old > 0) {
        live.text = r.games ? trf("%d game(s) connected", r.games) : std::string(tr("The game is too old for a preview"));
        live.tooltip = !r.error.empty() ? r.error : r.taken ? tr("Another program shows its own unsaved version of this effect in the game.") : m_live ? tr("Unsaved edits show in the running game and editor of this project.") : tr("Unsaved edits aren't shown in the game (Preview menu).");
        if (!r.error.empty() || r.taken || !r.games) live.color = mkkit::warning();
    }
    mkkit::statusBar({mkkit::unsavedStatus(dirty, [this] { saveAll(); }), std::move(bad),
                      {.text = d ? std::string("assets/effects/") + d->name + kExtension : std::string()}},
                     {std::move(live), std::move(cost), {.text = trf("%d particles", static_cast<int>(m_sim.particles().size()))}});
}

std::string App::effectDetail(const Effect& fx) {
    uint32_t count = 0;
    for (const Emitter& raw : fx.emitters) { // of one round
        const Emitter e = resolved(raw, fx.params);
        count += e.count + static_cast<uint32_t>(std::clamp(e.rate * e.duration * rateMean(e), 0.0f, static_cast<float>(kMaxParticles)));
        for (const Burst& b : e.bursts) // with every chance taken
            count += static_cast<uint32_t>(std::min<uint64_t>(static_cast<uint64_t>(b.count) * burstFirings(b, e.duration), kMaxParticles));
    }
    const std::string text = trf("%d particles, %.2g s", static_cast<int>(std::min(count, kMaxParticles)), static_cast<double>(playLength(fx)));
    return fx.emitters.size() == 1 ? text : trf("%d emitters", static_cast<int>(fx.emitters.size())) + ", " + text;
}

void App::drawList() {
    m_listFocused = false;
    bool* open = m_shell.dock.panel("Effects"); // nullptr: closed
    if (!open) return;
    if (ImGui::Begin(panelTitle(kIconEffects, "Effects").c_str(), open)) {
        m_listFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
        std::set<std::string> tags; // of all effects
        for (const Doc& d : m_docs) tags.insert(d.fx.tags.begin(), d.fx.tags.end());
        std::erase_if(m_tagsOn, [&](const std::string& t) { return !tags.contains(t); });
        const auto matches = [this](const Doc& d) {
            const auto has = [&](const std::string& tag) { return std::find(d.fx.tags.begin(), d.fx.tags.end(), tag) != d.fx.tags.end(); };
            if (!std::all_of(m_tagsOn.begin(), m_tagsOn.end(), has)) return false;
            return !m_search[0] || mkkit::fuzzyScore(d.name, m_search) > 0 || has(m_search);
        };
        const int shown = static_cast<int>(std::count_if(m_docs.begin(), m_docs.end(), matches));
        mkkit::searchField("##search", trf("Search (%s)", m_shell.commands.shortcutOf("Search").c_str()).c_str(), m_search, sizeof(m_search),
                           {.shown = shown, .total = static_cast<int>(m_docs.size()), .focus = std::exchange(m_focusSearch, false)});
        mkkit::Commands& c = m_shell.commands;
        // Every icon action has a second way in: a right-click item with its name (TOOL_DESIGN section 1)
        const auto context = [&c](const char* id, const char* command, const char* glyph) {
            if (!ImGui::BeginPopupContextItem(id)) return;
            c.menuItem(command, false, glyph);
            ImGui::EndPopup();
        };
        if (mkkit::iconButton(kIconAdd, tr("New effect"), {.iconFont = iconFont})) askName(NameFor::New);
        context("##newctx", "New effect", kIconAdd);
        ImGui::SameLine();
        ImGui::BeginDisabled(!current());
        if (mkkit::iconButton(kIconCopy, tr("Duplicate effect"), {.iconFont = iconFont})) askName(NameFor::Duplicate);
        context("##dupctx", "Duplicate effect", kIconCopy);
        ImGui::SameLine();
        if (mkkit::iconButton(kIconDelete, tr("Delete effect"), {.iconFont = iconFont})) c.run("Delete effect");
        context("##delctx", "Delete effect", kIconDelete);
        ImGui::EndDisabled();
        bool firstTag = true;
        for (const std::string& tag : tags) {
            if (!std::exchange(firstTag, false)) form::sameLineIfFits(ImGui::CalcTextSize(tag.c_str()).x + ImGui::GetFrameHeight());
            bool on = m_tagsOn.contains(tag);
            if (form::chip(tag.c_str(), &on)) {
                if (on) m_tagsOn.insert(tag);
                else m_tagsOn.erase(tag);
            }
        }
        if (m_docs.empty())
            mkkit::emptyState(tr("No effects in assets/effects yet."), [this] {
                if (mkkit::actionButton(kIconAdd, tr("New effect"), {.primary = true, .iconFont = iconFont})) askName(NameFor::New);
            });
        else if (shown == 0)
            mkkit::noMatches();
        // The ones in no folder, then folder by folder
        std::map<std::string, std::vector<int>> folders;
        for (int i = 0; i < static_cast<int>(m_docs.size()); ++i) {
            const Doc& d = m_docs[static_cast<size_t>(i)];
            const size_t slash = d.name.rfind('/');
            if (matches(d)) folders[slash == std::string::npos ? std::string() : d.name.substr(0, slash)].push_back(i);
        }
        for (const auto& [folder, list] : folders) {
            if (!folder.empty() && !form::foldSection(folder.c_str(), trf("%d effect(s)", static_cast<int>(list.size())).c_str(), true)) continue;
            for (const int i : list) drawEffectRow(i);
        }
        if (ImGui::BeginPopupContextWindow("##effectsctx", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems)) {
            c.menuItem("New effect", false, kIconAdd);
            ImGui::EndPopup();
        }
    }
    ImGui::End();
}

void App::drawEffectRow(int i) {
    const Doc& d = m_docs[static_cast<size_t>(i)];
    mkkit::Commands& c = m_shell.commands;
    ImGui::PushID(i);
    const int ignored = static_cast<int>(d.problems.size());
    std::string tooltip = ignored ? trf("%d line(s) the game ignores", ignored) : std::string();
    if (!d.fx.base.empty()) tooltip += (tooltip.empty() ? "" : "\n") + trf("Starts from %s", d.fx.base.c_str());
    for (size_t k = 0; k < d.fx.tags.size(); ++k) tooltip += (k ? ", " : tooltip.empty() ? "" : "\n") + d.fx.tags[k];
    if (mkkit::listRow({.id = "effect", .name = d.name.substr(d.name.rfind('/') + 1),
                        .detail = effectDetail(d.fx),
                        .state = ignored ? trf("%d ignored", ignored) : std::string(), .stateColor = mkkit::warning(),
                        .picture = [&](ImDrawList& draw, ImVec2 min, float size) { effectPicture(draw, min, size, d.name, d.fx); },
                        .selected = i == m_selected, .unsaved = d.dirty(), .tooltip = tooltip.empty() ? nullptr : tooltip.c_str()})) {
        m_selected = i;
        play();
    }
    if (ImGui::BeginPopupContextItem("##effectctx")) {
        m_selected = i; // the commands act on the selected effect
        c.menuItem("Play", false, kIconPlay);
        c.menuItem("Duplicate effect", false, kIconCopy);
        c.menuItem("Rename effect", false, kIconRename);
        c.menuItem("Delete effect", false, kIconDelete);
        if (d.onDisk) {
            ImGui::Separator();
            m_assetRename.menuItems(m_project, effectAsset(d.name), iconFont);
        }
        ImGui::Separator();
        c.menuItem("Save");
        c.menuItem("Reload from disk");
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

// Starting points, four in a row. Picking one offers its name too, unless a name was typed
void App::drawPresets() {
    // What New effect offers, by kind; what is not listed here is a basic
    static const char* const kCategories[] = {trn("All"), trn("Basics"), trn("Combat"), trn("Fire and smoke"), trn("Nature and weather"), trn("Magic and rewards"), trn("Yours")};
    static const std::map<std::string_view, int> kCategoryOf = {
        {"muzzle", 2}, {"impact", 2}, {"fireball", 2}, {"explosion", 2}, {"shockwave", 2}, {"lightning", 2}, {"debris", 2},
        {"campfire", 3}, {"torch", 3}, {"column", 3}, {"steam", 3},
        {"rain", 4}, {"snow", 4}, {"fountain", 4}, {"splash", 4}, {"leaves", 4}, {"tornado", 4},
        {"magic", 5}, {"heal", 5}, {"levelup", 5}, {"pickup", 5}, {"portal", 5}, {"teleport", 5}, {"aura", 5}, {"confetti", 5}, {"firework", 5}, {"charge", 5},
    };
    const float dpi = form::dpi(), tile = 108.0f * dpi, picture = 88.0f * dpi;
    const int built = static_cast<int>(builtinPresets().size()), count = built + static_cast<int>(m_ownPresets.size());
    const ImGuiStyle& style = ImGui::GetStyle();
    const ImVec2 screen = ImGui::GetMainViewport()->Size;
    const int columns = std::clamp(static_cast<int>((screen.x - 120.0f * dpi) / (tile + style.ItemSpacing.x)), 3, 6);
    const float rowHeight = picture + ImGui::GetTextLineHeight() + 20.0f * dpi + style.ItemSpacing.y;
    const float width = static_cast<float>(columns) * (tile + style.ItemSpacing.x) + style.ScrollbarSize + style.WindowPadding.x;
    const float height = std::clamp(screen.y - 330.0f * dpi, rowHeight * 1.5f, rowHeight * 3.2f);
    int remove = -1;

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(tr("Start from:"));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(220.0f * dpi);
    ImGui::InputTextWithHint("##presetsearch", tr("Search"), m_presetSearch, sizeof(m_presetSearch), ImGuiInputTextFlags_EscapeClearsAll);
    if (m_ownPresets.empty() && m_presetCategory == 6) m_presetCategory = 0;
    const float left = ImGui::GetCursorPosX();
    for (int c = 0; c < (m_ownPresets.empty() ? 6 : 7); ++c) {
        bool on = m_presetCategory == c;
        if (c) {
            const float needed = ImGui::CalcTextSize(tr(kCategories[c])).x + ImGui::GetFrameHeight();
            if (ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + style.ItemSpacing.x + needed <= left + width) ImGui::SameLine();
        }
        if (form::chip(tr(kCategories[c]), &on)) m_presetCategory = c; // one is on: a click on it keeps it
    }

    const auto idOf = [&](int i) { return i >= built ? m_ownPresets[static_cast<size_t>(i - built)].first : std::string(builtinPresets()[static_cast<size_t>(i)].id); };
    const auto nameOf = [&](int i) { return i >= built ? m_ownPresets[static_cast<size_t>(i - built)].first : std::string(tr(builtinPresets()[static_cast<size_t>(i)].name)); };
    const std::string_view search = m_presetSearch;
    const auto contains = [](std::string_view text, std::string_view part) {
        const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
        return std::search(text.begin(), text.end(), part.begin(), part.end(), [&](char a, char b) { return lower(a) == lower(b); }) != text.end();
    };
    std::vector<int> listed;
    for (int i = 0; i < count; ++i) {
        const auto found = kCategoryOf.find(idOf(i));
        const int category = i >= built ? 6 : found != kCategoryOf.end() ? found->second : 1;
        if (m_presetCategory && category != m_presetCategory) continue;
        if (!search.empty() && !contains(nameOf(i), search) && !contains(idOf(i), search)) continue;
        listed.push_back(i);
    }
    const auto pick = [&](int i) {
        m_preset = i;
        if (m_offered == m_name) {
            m_offered = freeName(idOf(i));
            std::snprintf(m_name, sizeof(m_name), "%s", m_offered.c_str());
        }
    };
    // Create takes what is marked: never one that the search or the category hides
    if (!listed.empty() && std::find(listed.begin(), listed.end(), m_preset) == listed.end()) pick(listed[0]);

    ImGui::BeginChild("##presets", ImVec2(width, height), ImGuiChildFlags_Borders);
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    if (listed.empty()) ImGui::TextDisabled("%s", tr("Nothing has these words."));
    for (size_t n = 0; n < listed.size(); ++n) {
        const int i = listed[n];
        const bool own = i >= built;
        const std::string id = idOf(i), name = nameOf(i);
        const Effect& fx = own ? m_ownPresets[static_cast<size_t>(i - built)].second : builtinPresets()[static_cast<size_t>(i)].fx;
        if (n % static_cast<size_t>(columns)) ImGui::SameLine();
        ImGui::PushID(i);
        const ImVec2 min = ImGui::GetCursorScreenPos(), size(tile, picture + ImGui::GetTextLineHeight() + 20.0f * dpi), max(min.x + size.x, min.y + size.y);
        if (ImGui::Selectable("##preset", i == m_preset, ImGuiSelectableFlags_NoAutoClosePopups, size)) pick(i);
        const bool hovered = ImGui::IsItemHovered();
        const ImVec2 at(min.x + (tile - picture) * 0.5f, min.y + 8.0f * dpi);
        const std::string key = std::string(own ? "?new own " : "?new ") + id; // "?": no effect has it
        if (ImGui::IsItemVisible()) {
            if (hovered) livePicture(draw, at, picture, key, fx); // the one under the mouse plays
            else effectPicture(draw, at, picture, key, fx);
        }
        const float text = std::min(ImGui::CalcTextSize(name.c_str()).x, tile);
        ImGui::PushStyleColor(ImGuiCol_Text, style.Colors[i == m_preset ? ImGuiCol_Text : ImGuiCol_TextDisabled]);
        ImGui::RenderTextEllipsis(&draw, ImVec2(min.x + (tile - text) * 0.5f, min.y + picture + 12.0f * dpi), max, max.x, name.c_str(), nullptr, nullptr);
        ImGui::PopStyleColor();
        if (hovered && ImGui::CalcTextSize(name.c_str()).x > tile) ImGui::SetTooltip("%s", name.c_str());
        if (i == m_preset) draw.AddRect(min, max, ImGui::GetColorU32(form::accent()), style.FrameRounding, 0, 2.0f * dpi);
        if (own && ImGui::BeginPopupContextItem("##presetctx")) {
            if (ImGui::MenuItem(tr("Delete preset"))) remove = i - built;
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    if (remove >= 0) {
        std::error_code ec;
        const std::string name = m_ownPresets[static_cast<size_t>(remove)].first;
        fs::remove(mkcontract::pathOf(m_userDir) / "presets" / mkcontract::pathOf(name + kExtension), ec);
        if (ec) m_notices.add(trf("Cannot delete %s: %s", name.c_str(), ec.message().c_str()), true);
        loadPresets();
        m_preset = 0;
    }
    ImGui::Spacing();
}

void App::drawNameDialog() {
    if (m_nameOpen) ImGui::OpenPopup("###name");
    const bool renaming = m_nameFor == NameFor::Rename, preset = m_nameFor == NameFor::Preset;
    const char* heading = renaming ? tr("Rename effect") : m_nameFor == NameFor::Duplicate ? tr("Duplicate effect") : m_nameFor == NameFor::Preset ? tr("Save as preset") : tr("New effect");
    if (ImGui::BeginPopupModal((std::string(heading) + "###name").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        if (m_nameFor == NameFor::New) drawPresets();
        ImGui::TextUnformatted(preset ? tr("Name (letters, digits, _ and -):") : tr("Name (letters, digits, _ and -; fire/torch is in the folder fire):"));
        if (std::exchange(m_nameFocus, false)) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(260.0f * form::dpi());
        ImGui::InputText("##name", m_name, sizeof(m_name));
        const std::string name = m_name;
        const bool taken = !preset && std::any_of(m_docs.begin(), m_docs.end(), [&](const Doc& d) { return d.name == name && !(renaming && &d == current()); });
        const bool valid = preset ? validName(name) : validEffectName(name), ok = valid && !taken;
        if (taken) ImGui::TextDisabled("%s", tr("An effect has this name."));
        else if (!valid) ImGui::TextDisabled("%s", tr("Use letters, digits, _ and - only."));
        if (m_uses > 0) ImGui::TextDisabled("%s", trf("%d place(s) in the project use it and get the new name.", m_uses).c_str());
        if (m_maybeUses > 0) ImGui::TextDisabled("%s", trf("%d place(s) have the same word, such as game code, and keep it: look at Where it is used.", m_maybeUses).c_str());
        ImGui::BeginDisabled(!ok);
        const bool create = mkkit::actionButton(renaming ? kIconRename : preset ? kIconSave : kIconAdd, renaming ? tr("Rename") : preset ? tr("Save") : tr("Create"), {.primary = true, .iconFont = iconFont}) || (ok && mkkit::confirmPressed());
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (mkkit::actionButton(kIconCancel, tr("Cancel"), {.iconFont = iconFont}) || mkkit::cancelPressed()) {
            m_nameOpen = false;
            ImGui::CloseCurrentPopup();
        } else if (create) {
            m_nameOpen = false;
            applyName(name);
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void App::drawAssetRename() {
    using Kind = mkkit::AssetRename::Result::Kind;
    const auto result = m_assetRename.draw(anyDirty(), iconFont);
    if (result.kind == Kind::Renamed) {
        m_notices.add(mkkit::AssetRename::sentence(result.done));
        assetsRenamed(result.done);
    } else if (result.kind == Kind::Open) {
        const auto doc = std::find_if(m_docs.begin(), m_docs.end(), [&](const Doc& d) { return result.use.file == "assets/" + effectAsset(d.name); });
        std::string error;
        if (doc != m_docs.end()) selectName(std::string(doc->name));
        else if (!mkkit::openFile(m_project, result.use.file, error)) m_notices.add(trf("Cannot open %s: %s", result.use.file.c_str(), error.c_str()), true);
    }
}

void App::undoAssetRename() {
    mkcontract::AssetRename done;
    std::string notice;
    const bool ok = mkkit::AssetRename::undo(m_project, done, notice);
    m_notices.add(notice, !ok);
    if (ok) assetsRenamed(done);
}

// Nothing is unsaved here: a rename and its undo ask for that
void App::assetsRenamed(const mkcontract::AssetRename& done) {
    std::string selected = current() ? current()->name : std::string();
    for (const std::string& name : effectNames(m_project))
        for (const auto& m : done.moves)
            if (current() && m.from == "assets/" + effectAsset(current()->name) && m.to == "assets/" + effectAsset(name)) selected = name;
    m_history.clear(); // the steps before know the files by their old names
    scan();
    selectName(selected);
}

void App::drawDeleteDialog() {
    if (!m_deleteOpen) return;
    const Doc* d = current();
    if (!d) {
        m_deleteOpen = false;
        return;
    }
    ImGui::OpenPopup("###delete");
    if (!ImGui::BeginPopupModal((std::string(tr("Delete effect")) + "###delete").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextUnformatted(trf("Delete %s?", (std::string("assets/effects/") + d->name + kExtension).c_str()).c_str());
    if (m_uses > 0) {
        ImGui::PushStyleColor(ImGuiCol_Text, mkkit::warning());
        ImGui::TextUnformatted(trf("%d place(s) in the project use it and will show nothing.", m_uses).c_str());
        ImGui::PopStyleColor();
    }
    if (m_derived > 0) {
        ImGui::PushStyleColor(ImGuiCol_Text, mkkit::warning());
        ImGui::TextUnformatted(trf("%d effect(s) start from it and will lose what they take from it.", m_derived).c_str());
        ImGui::PopStyleColor();
    }
    ImGui::TextDisabled("%s", tr("Undo brings it back until you close MkFx or open another project."));
    ImGui::Spacing();
    const bool yes = mkkit::actionButton(kIconDelete, tr("Delete"), {.primary = true, .iconFont = iconFont}) || mkkit::confirmPressed();
    ImGui::SameLine();
    const bool no = mkkit::actionButton(kIconCancel, tr("Cancel"), {.iconFont = iconFont}) || mkkit::cancelPressed();
    if (yes || no) {
        m_deleteOpen = false;
        ImGui::CloseCurrentPopup();
        if (yes && !no) deleteEffect();
    }
    ImGui::EndPopup();
}

void App::keepUnsaved(double dt) {
    m_time += dt;
    const std::string folder = std::string("assets/") + kFolder + "/";
    const bool ok = m_recovery.update(m_time, [&] {
        std::vector<mkkit::RecoveryFile> files;
        for (const Doc& d : m_docs)
            if (d.dirty()) files.push_back({folder + d.name + kExtension, textOf(d)});
        return files;
    });
    if (!ok) m_notices.warn(mkkit::recoveryWriteProblem());
    if (mkkit::recoveryDialog(m_recovery, iconFont) != mkkit::RecoveryAnswer::Recover) return;
    beforeEdit();
    std::string first;
    for (const mkkit::RecoveryFile& f : m_recovery.take()) {
        const std::string name = f.path.substr(folder.size(), f.path.size() - folder.size() - std::string_view(kExtension).size());
        Effect fx;
        std::vector<Problem> problems;
        const auto bases = [this](const std::string& base, std::string& text) { // as they are open here
            const Doc* d = findDoc(m_docs, base);
            if (d) text = write(standalone(d->fx));
            return d != nullptr;
        };
        parse(f.text, fx, &problems, nullptr, bases);
        const Doc* from = fx.base.empty() ? nullptr : findDoc(m_docs, fx.base);
        const std::optional<Effect> base = from ? std::optional(standalone(from->fx)) : std::nullopt;
        const auto doc = std::find_if(m_docs.begin(), m_docs.end(), [&](const Doc& d) { return d.name == name; });
        if (doc != m_docs.end()) doc->fx = fx, doc->base = base;
        else { // a new effect, or its file is gone
            Doc d;
            d.name = name;
            d.fx = fx;
            d.base = base;
            m_docs.push_back(std::move(d));
        }
        if (first.empty()) first = name;
    }
    selectName(first);
}

// Before a quit or another project: nothing is saved or dropped without the answer
// A folder without assets (a new one, or not a MealKit project): offer to start effects in it instead of only refusing
void App::drawStartHereDialog() {
    const std::string id = std::string(tr("Start effects here?")) + "###starthere";
    if (!m_startHere.empty() && !ImGui::IsPopupOpen(id.c_str())) ImGui::OpenPopup(id.c_str());
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(id.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::Text(tr("This folder has no effects yet: %s"), m_startHere.c_str());
    ImGui::TextUnformatted(tr("MkFx keeps effects in assets/effects. Make that folder to start."));
    if (mkkit::actionButton(kIconAdd, tr("Start effects here"), {.primary = true, .iconFont = iconFont})) {
        const std::string folder = std::exchange(m_startHere, {});
        std::error_code ec;
        fs::create_directories(mkcontract::pathOf(folder) / "assets" / "effects", ec);
        if (ec) m_notices.add(trf("Cannot write %s", "assets/effects"), true);
        else requestProject(folder);
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if (mkkit::actionButton(kIconCancel, tr("Cancel"), {.iconFont = iconFont}) || mkkit::cancelPressed()) {
        m_startHere.clear();
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void App::drawUnsavedDialog() {
    if (!m_quitAsked && m_nextProject.empty()) return;
    const auto proceed = [this] {
        if (m_quitAsked) m_quitConfirmed = true;
        else openProject(std::exchange(m_nextProject, std::string()));
    };
    if (!anyDirty()) {
        proceed();
        return;
    }
    std::vector<std::string> files;
    for (const Doc& d : m_docs)
        if (d.dirty()) files.push_back(d.name + kExtension);
    switch (mkkit::unsavedDialog(files, iconFont)) {
    case mkkit::UnsavedAnswer::Save:
        if (saveAll()) proceed(); // else the notice says why, and the question stays
        break;
    case mkkit::UnsavedAnswer::Discard: proceed(); break;
    case mkkit::UnsavedAnswer::Cancel:
        m_quitAsked = false;
        m_nextProject.clear();
        break;
    case mkkit::UnsavedAnswer::None: break;
    }
}

} // namespace mkfx::tool

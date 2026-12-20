#include "App.h"
#include "Strings.h"

#include <mkcontract/Files.h>
#include <mkkit/Style.h>
#include <mkkit/ColorPicker.h>
#include <mkkit/Controls.h>
#include <mkkit/Form.h>
#include <mkkit/FuzzyMatch.h>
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
constexpr const char* kIconSave = "\xEF\x99\xBF"; // save
constexpr const char* kIconCancel = "\xEF\x8D\xA9"; // dismiss
constexpr const char* kIconDiscard = "\xEF\x86\x99"; // arrow_undo don't save
constexpr const char* kIconStop = "\xEF\x9C\xAA";       // stop: clear the particles
constexpr const char* kIconFolder = "\xEF\x90\x98";     // folder: open a project folder
constexpr const char* kIconEffects = "\xEF\x9E\xAE";    // text_bullet_list_tree: Effects (list)
constexpr const char* kIconPreview = "\xEF\x8D\x99";    // desktop: Preview
constexpr const char* kIconInspector = "\xEE\xA2\xBD";  // panel_right: Effect (inspector)

constexpr float kPi = 3.14159265f;
constexpr float kFov = 50.0f * kPi / 180.0f;
constexpr Vec3 kTarget{0.0f, 0.6f, 0.0f}; // the camera looks a little above the emitter
constexpr int kSoftSteps = 32;           // disc textures per softness step
constexpr int kDiscSize = 64;

long long writeTime(const std::string& path) {
    std::error_code ec;
    const auto t = fs::last_write_time(mkcontract::pathOf(path), ec);
    return ec ? 0 : static_cast<long long>(t.time_since_epoch().count());
}

ImU32 imColor(Color c) { return IM_COL32(c.r(), c.g(), c.b(), c.a()); }

// The camera of the preview: orbit around kTarget
struct View {
    Vec3 eye, right, up, forward;
    float focal = 1.0f;
    ImVec2 center;
    bool project(Vec3 p, ImVec2& out, float& depth) const {
        const Vec3 d{p.x - eye.x, p.y - eye.y, p.z - eye.z};
        depth = d.x * forward.x + d.y * forward.y + d.z * forward.z;
        if (depth < 0.05f) return false;
        const float x = d.x * right.x + d.y * right.y + d.z * right.z, y = d.x * up.x + d.y * up.y + d.z * up.z;
        out = ImVec2(center.x + x * focal / depth, center.y - y * focal / depth);
        return true;
    }
};

View makeView(float yaw, float pitch, float distance, ImVec2 a, ImVec2 b) {
    View v;
    const float cp = std::cos(pitch);
    v.eye = Vec3{kTarget.x + distance * cp * std::sin(yaw), kTarget.y + distance * std::sin(pitch), kTarget.z + distance * cp * std::cos(yaw)};
    Vec3 f{kTarget.x - v.eye.x, kTarget.y - v.eye.y, kTarget.z - v.eye.z};
    const float fl = std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z);
    v.forward = Vec3{f.x / fl, f.y / fl, f.z / fl};
    Vec3 r{-v.forward.z, 0.0f, v.forward.x}; // forward x world up
    const float rl = std::max(1e-4f, std::sqrt(r.x * r.x + r.z * r.z));
    v.right = Vec3{r.x / rl, 0.0f, r.z / rl};
    v.up = Vec3{v.right.y * v.forward.z - v.right.z * v.forward.y, v.right.z * v.forward.x - v.right.x * v.forward.z,
                v.right.x * v.forward.y - v.right.y * v.forward.x};
    v.center = ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
    v.focal = (b.y - a.y) * 0.5f / std::tan(kFov * 0.5f);
    return v;
}

} // namespace

void App::init(const std::string& project, const std::string& userDir) {
    mkkit::loadLanguage();
    if (!languageOverride.empty()) setLanguage(languageOverride);
    m_userDir = userDir;
    buildCommands();
    std::string folder = project;
    if (folder.empty() && !userDir.empty()) folder = mkcontract::readKey(userDir + "MkFx.txt", "project");
    if (folder.empty()) { // started inside a project
        std::error_code ec;
        if (fs::is_directory(fs::current_path(ec) / "assets" / "effects", ec)) folder = mkcontract::utf8Of(fs::current_path(ec));
    }
    if (!folder.empty()) openProject(folder, !project.empty());
}

void App::buildCommands() {
    const auto has = [this] { return current() != nullptr; };
    const auto open = [this] { return !m_project.empty(); };
    using namespace mkkit::keys;
    m_shell.setup(&tr, m_userDir, iconFont, {
        {.name = trn("Open project folder"), .chord = kOpen,
         .run = [this] {
             m_dialogDone = false;
             SDL_ShowOpenFolderDialog(
                 [](void* user, const char* const* list, int) {
                     App* app = static_cast<App*>(user);
                     std::lock_guard<std::mutex> lock(app->m_dialogMutex);
                     app->m_dialogResult = list && list[0] ? list[0] : "";
                     app->m_dialogDone = true;
                 },
                 this, window, m_project.empty() ? nullptr : m_project.c_str(), false);
         },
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
        {.name = trn("New effect"), .chord = kNew, .enabled = open, .run = [this] { newEffect(false); }},
        {.name = trn("Duplicate effect"), .chord = kDuplicate, .enabled = has, .run = [this] { newEffect(true); }},
        {.name = trn("Search"), .chord = kFind,
         .run = [this] {
             ImGui::SetWindowFocus("###Effects");
             m_focusSearch = true;
         },
         .flags = mkkit::kWhileTyping},
        {.name = trn("Play"), .chord = ImGuiKey_F5, .chord2 = ImGuiKey_Space, .enabled = has, .run = [this] { play(); }, .section = trn("Preview")},
        {.name = trn("Clear particles"), .chord = ImGuiKey_Escape, .run = [this] { m_emitter.clear(); },
         .keysApply = [] { return !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId); }},
        {.name = trn("Pause"), .chord = ImGuiKey_P, .run = [this] { m_paused = !m_paused; }},
        {.name = trn("Repeat bursts"), .chord = ImGuiKey_L, .run = [this] { m_loop = !m_loop; }},
        {.name = trn("Reset camera"), .chord = ImGuiKey_Home,
         .run = [this] {
             m_yaw = 0.6f;
             m_pitch = 0.35f;
             m_distance = 6.0f;
         }},
        {.name = trn("Effects"), .run = [] { ImGui::SetWindowFocus("###Effects"); }, .section = trn("View")},
        {.name = trn("Preview"), .run = [] { ImGui::SetWindowFocus("###Preview"); }},
        {.name = trn("Effect"), .run = [] { ImGui::SetWindowFocus("###Effect"); }},
    });
    m_shell.shortcuts.fixedTitle = trn("Preview");
    m_shell.shortcuts.fixed = {{trn("Turn the camera"), trn("Left or right drag")}, {trn("Zoom"), trn("Mouse wheel")}};
}

// ---------------------------------------------------------------- Files

std::string App::effectPath(const std::string& name) const { return mkcontract::joinPath(m_folder, name + kExtension); }

bool App::openProject(const std::string& folder, bool remember) {
    std::error_code ec;
    const fs::path root = mkcontract::pathOf(folder);
    if (!fs::is_directory(root / "assets", ec)) {
        m_notices.add(trf("%s has no assets folder (not a MealKit project)", folder.c_str()), true);
        return false;
    }
    if (anyDirty() && !saveAll()) return false;
    m_project = mkcontract::utf8Of(root);
    m_folder = mkcontract::utf8Of(root / "assets" / kFolder);
    m_docs.clear();
    m_history.clear();
    m_selected = -1;
    m_emitter.clear();
    scan();
    if (!m_docs.empty()) m_selected = 0;
    (void)remember; // every project opened becomes the next start's
    if (!m_userDir.empty()) mkcontract::writeKey(m_userDir + "MkFx.txt", "project", m_project);
    return true;
}

void App::readDoc(Doc& doc) {
    std::string text;
    const std::string path = effectPath(doc.name);
    doc.problems.clear();
    doc.saved = Effect{};
    doc.onDisk = mkcontract::readFile(path, text);
    if (doc.onDisk) {
        if (!parse(text, doc.saved, &doc.problems)) doc.saved = Effect{};
        doc.time = writeTime(path);
    }
    doc.fx = doc.saved;
}

void App::scan() {
    std::vector<std::string> names;
    std::error_code ec;
    for (fs::directory_iterator it(mkcontract::pathOf(m_folder), ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec) || it->path().extension() != kExtension) continue;
        names.push_back(mkcontract::utf8Of(it->path().stem()));
    }
    std::sort(names.begin(), names.end());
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
    bool listChanged = false;
    std::error_code ec;
    size_t onDisk = 0;
    for (fs::directory_iterator it(mkcontract::pathOf(m_folder), ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec) && it->path().extension() == kExtension) {
            ++onDisk;
            const std::string name = mkcontract::utf8Of(it->path().stem());
            if (std::none_of(m_docs.begin(), m_docs.end(), [&](const Doc& d) { return d.name == name; })) listChanged = true;
        }
    if (onDisk != static_cast<size_t>(std::count_if(m_docs.begin(), m_docs.end(), [](const Doc& d) { return d.onDisk; }))) listChanged = true;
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
            m_notices.add(trf("%s changed on disk; your unsaved edits are kept (Reload from disk to take the file)", d.name.c_str()), true);
        } else {
            readDoc(d);
            m_notices.add(trf("%s changed on disk and was reloaded", d.name.c_str()));
        }
    }
}

bool App::save(Doc& doc) {
    std::error_code ec;
    fs::create_directories(mkcontract::pathOf(m_folder), ec);
    const std::string path = effectPath(doc.name);
    if (!mkcontract::writeFile(path, write(doc.fx))) {
        m_notices.add(trf("Cannot write %s", path.c_str()), true);
        return false;
    }
    doc.saved = doc.fx;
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
    if (p.has_extension() && p.extension() == kExtension) n = mkcontract::utf8Of(p.stem());
    for (int i = 0; i < static_cast<int>(m_docs.size()); ++i)
        if (m_docs[static_cast<size_t>(i)].name == n) {
            m_selected = i;
            play();
            return;
        }
    m_notices.add(trf("No effect named %s", n.c_str()), true);
}

void App::newEffect(bool duplicate) {
    m_nameOpen = true;
    m_nameFocus = true;
    m_nameDuplicate = duplicate && current();
    std::string base = m_nameDuplicate ? current()->name : "effect";
    std::string name = base;
    for (int i = 2; std::any_of(m_docs.begin(), m_docs.end(), [&](const Doc& d) { return d.name == name; }); ++i) name = base + std::to_string(i);
    std::snprintf(m_name, sizeof(m_name), "%s", name.c_str());
}

void App::undo(bool redo) {
    const std::string name = current() ? current()->name : std::string();
    if (!m_history.step(!redo, m_docs)) return;
    m_selected = -1;
    for (int i = 0; i < static_cast<int>(m_docs.size()); ++i)
        if (m_docs[static_cast<size_t>(i)].name == name) m_selected = i;
    if (m_selected < 0 && !m_docs.empty()) m_selected = 0;
}

void App::play() {
    Doc* d = current();
    if (!d) return;
    m_emitter.spawn(d->fx, Vec3{}, m_strength);
    m_sinceBurst = 0.0f;
    m_previewOf = m_selected;
}

std::string App::title() const {
    std::string t = "MkFx";
    const Doc* d = m_selected >= 0 && m_selected < static_cast<int>(m_docs.size()) ? &m_docs[static_cast<size_t>(m_selected)] : nullptr;
    if (d) t = d->name + (d->dirty() ? " *" : "") + " - " + t;
    if (!m_project.empty()) t += " - " + mkcontract::utf8Of(mkcontract::pathOf(m_project).filename());
    return t;
}

void App::shutdown() {
    for (auto& [step, texture] : m_discs) SDL_DestroyTexture(texture);
    m_discs.clear();
}

// ---------------------------------------------------------------- Screen

void App::frame(double dt) {
    if (languageOverride.empty()) mkkit::followLanguage();
    if (m_dialogDone.exchange(false)) {
        std::string folder;
        {
            std::lock_guard<std::mutex> lock(m_dialogMutex);
            folder = m_dialogResult;
        }
        if (!folder.empty()) openProject(folder, true);
    }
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
        m_nameOpen);
    drawMenu();
    const ImGuiID dockspace = ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_PassthruCentralNode);
    if (!m_layoutDone) layoutDocks(dockspace);
    drawList();
    drawPreview(dt);
    drawInspector();
    drawNameDialog();
    drawQuitDialog();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const float gap = 12.0f * form::dpi();
    m_notices.drawToast(ImVec2(vp->WorkPos.x + vp->WorkSize.x - gap, vp->WorkPos.y + vp->WorkSize.y - gap), iconFont);
}

void App::layoutDocks(unsigned dockspace) {
    m_layoutDone = true;
    if (ImGui::DockBuilderGetNode(dockspace) && ImGui::DockBuilderGetNode(dockspace)->IsSplitNode() &&
        ImGui::FindWindowSettingsByID(ImHashStr("###Effects")))
        return; // imgui.ini has a layout
    ImGui::DockBuilderRemoveNode(dockspace);
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);
    ImGuiID rest = dockspace;
    const ImGuiID left = ImGui::DockBuilderSplitNode(rest, ImGuiDir_Left, 0.18f, nullptr, &rest);
    const ImGuiID right = ImGui::DockBuilderSplitNode(rest, ImGuiDir_Right, 0.34f, nullptr, &rest);
    ImGui::DockBuilderDockWindow("###Effects", left);
    ImGui::DockBuilderDockWindow("###Preview", rest);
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
        for (const char* name : {"Open project folder", "Save", "Save all", "Reload from disk", "Quit"}) c.menuItem(name);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(tr("Edit"))) {
        for (const char* name : {"Undo", "Redo", "New effect", "Duplicate effect", "Search"}) c.menuItem(name);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(tr("Preview"))) {
        c.menuItem("Play");
        c.menuItem("Clear particles");
        c.menuItem("Pause", m_paused);
        c.menuItem("Repeat bursts", m_loop);
        c.menuItem("Reset camera");
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu(tr("View"))) {
        for (const char* name : {"Command Palette", "Keyboard Shortcuts", "Effects", "Preview", "Effect"}) c.menuItem(name);
        ImGui::EndMenu();
    }
    const mkkit::LanguagePick pick = mkkit::languageButton(iconFont, tr("Language"));
    if (pick != mkkit::LanguagePick::None) languageOverride.clear();
    if (pick == mkkit::LanguagePick::NotSaved) m_notices.add(tr("Cannot save the language"), true);
    ImGui::EndMainMenuBar();
}

void App::drawList() {
    m_listFocused = false;
    if (ImGui::Begin(panelTitle(kIconEffects, "Effects").c_str())) {
        m_listFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
        if (m_project.empty()) {
            mkkit::emptyState(tr("Open a MealKit project folder to edit its effects (assets/effects/*.fx)."), [this] {
                if (mkkit::actionButton(kIconFolder, tr("Open project folder"), {.primary = true, .iconFont = iconFont}))
                    m_shell.commands.run("Open project folder");
            });
            ImGui::End();
            return;
        }
        const auto matches = [this](const Doc& d) { return !m_search[0] || mkkit::fuzzyScore(d.name, m_search) > 0; };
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
        if (mkkit::iconButton(kIconAdd, tr("New effect"), {.iconFont = iconFont, .detail = nullptr})) newEffect(false);
        context("##newctx", "New effect", kIconAdd);
        ImGui::SameLine();
        ImGui::BeginDisabled(!current());
        if (mkkit::iconButton(kIconCopy, tr("Duplicate effect"), {.iconFont = iconFont})) newEffect(true);
        context("##dupctx", "Duplicate effect", kIconCopy);
        ImGui::EndDisabled();
        if (m_docs.empty())
            mkkit::emptyState(tr("No effects in assets/effects yet."), [this] {
                if (mkkit::actionButton(kIconAdd, tr("New effect"), {.primary = true, .iconFont = iconFont})) newEffect(false);
            });
        else if (shown == 0)
            mkkit::noMatches();
        for (int i = 0; i < static_cast<int>(m_docs.size()); ++i) {
            const Doc& d = m_docs[static_cast<size_t>(i)];
            if (!matches(d)) continue;
            ImGui::PushID(i);
            const std::string label = d.name + (d.dirty() ? " *" : "");
            if (ImGui::Selectable(label.c_str(), i == m_selected)) {
                m_selected = i;
                play();
            }
            if (i == m_selected) mkkit::selectionBar(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
            if (ImGui::BeginPopupContextItem("##effectctx")) {
                m_selected = i; // the commands act on the selected effect
                c.menuItem("Play", false, kIconPlay);
                c.menuItem("Duplicate effect", false, kIconCopy);
                ImGui::Separator();
                c.menuItem("Save");
                c.menuItem("Reload from disk");
                ImGui::EndPopup();
            }
            if (!d.problems.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
                ImGui::SetTooltip("%s", trf("%d line(s) the game ignores", static_cast<int>(d.problems.size())).c_str());
            ImGui::PopID();
        }
        if (ImGui::BeginPopupContextWindow("##effectsctx", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems)) {
            c.menuItem("New effect", false, kIconAdd);
            ImGui::EndPopup();
        }
    }
    ImGui::End();
}

SDL_Texture* App::discTexture(float softness, bool additive) {
    const int step = std::clamp(static_cast<int>(std::lround(softness * kSoftSteps)), 0, kSoftSteps) * 2 + (additive ? 1 : 0);
    if (const auto it = m_discs.find(step); it != m_discs.end()) return it->second;
    if (!renderer) return nullptr;
    // Particle.hlsl: alpha = 1 - smoothstep(1 - max(softness, 0.02), 1, d), nothing outside d = 1. White, premultiplied
    std::vector<uint32_t> pixels(kDiscSize * kDiscSize);
    const float edge = std::max(static_cast<float>(step / 2) / kSoftSteps, 0.02f);
    for (int y = 0; y < kDiscSize; ++y)
        for (int x = 0; x < kDiscSize; ++x) {
            const float u = (x + 0.5f) / kDiscSize * 2.0f - 1.0f, v = (y + 0.5f) / kDiscSize * 2.0f - 1.0f;
            const float d = std::sqrt(u * u + v * v);
            float a = 0.0f;
            if (d < 1.0f) {
                const float t = std::clamp((d - (1.0f - edge)) / edge, 0.0f, 1.0f);
                a = 1.0f - t * t * (3.0f - 2.0f * t);
            }
            const uint32_t b = static_cast<uint32_t>(a * 255.0f + 0.5f);
            // Additive: alpha 0 in the texture, so the blend adds (ImGui drops a vertex color with alpha 0, so it can't carry it)
            pixels[static_cast<size_t>(y * kDiscSize + x)] = b | (b << 8) | (b << 16) | (additive ? 0u : (b << 24));
        }
    SDL_Texture* t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, kDiscSize, kDiscSize);
    if (!t) return nullptr;
    SDL_UpdateTexture(t, nullptr, pixels.data(), kDiscSize * 4);
    // The engine's one premultiplied blend: normal particles carry their alpha, additive ones alpha 0
    const SDL_BlendMode premultiplied = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD,
                                                                   SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD);
    if (!SDL_SetTextureBlendMode(t, premultiplied)) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
    m_discs[step] = t;
    return t;
}

void App::drawPreview(double dt) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    const bool visible = ImGui::Begin(panelTitle(kIconPreview, "Preview").c_str());
    ImGui::PopStyleVar();
    Doc* d = current();
    // The particles follow the selected effect; another one selected: start over with it
    if (m_previewOf != m_selected) {
        m_emitter.clear();
        m_previewOf = m_selected;
        m_sinceBurst = 1e9f;
    }
    if (d && !m_paused) {
        const float step = static_cast<float>(std::min(dt, 0.1)) * m_timeScale; // the engine clamps a frame to 0.1 s too
        m_emitter.step(d->fx, step);
        m_sinceBurst += step;
        if (m_loop && m_sinceBurst >= std::max(m_interval, 0.05f)) play();
    }
    if (!visible) {
        ImGui::End();
        return;
    }
    const float pad = ImGui::GetStyle().WindowPadding.x;
    // Toolbar
    ImGui::SetCursorPos(ImVec2(pad, ImGui::GetCursorPosY() + pad * 0.5f));
    ImGui::BeginDisabled(!d);
    if (mkkit::iconButton(kIconPlay, tr("Play"), {.iconFont = iconFont, .detail = m_shell.commands.shortcutOf("Play").c_str()})) play();
    if (ImGui::BeginPopupContextItem("##playctx")) {
        m_shell.commands.menuItem("Play", false, kIconPlay);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (mkkit::iconButton(kIconStop, tr("Clear particles"), {.iconFont = iconFont})) m_emitter.clear();
    if (ImGui::BeginPopupContextItem("##clearctx")) {
        m_shell.commands.menuItem("Clear particles", false, kIconStop);
        ImGui::EndPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    mkkit::checkbox(tr("Repeat"), &m_loop);
    ImGui::SameLine();
    mkkit::checkbox(tr("Pause"), &m_paused);
    ImGui::SameLine();
    mkkit::checkbox(tr("Guides"), &m_guides);
    ImGui::SameLine();
    mkkit::checkbox(tr("Grid"), &m_grid);
    const float d1 = form::dpi();
    ImGui::SetCursorPosX(pad);
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", tr("Every"));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f * d1);
    form::slider("##interval", &m_interval, 0.1f, 5.0f, "%.2f s");
    ImGui::SameLine();
    ImGui::TextDisabled("%s", tr("Strength"));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f * d1);
    form::slider("##strength", &m_strength, 0.0f, 1.0f, "%.2f");
    ImGui::SetItemTooltip("%s", tr("The feedback row's strength: scales the particle count"));
    ImGui::SameLine();
    ImGui::TextDisabled("%s", tr("Speed"));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f * d1);
    form::slider("##speed", &m_timeScale, 0.05f, 2.0f, "%.2fx");
    ImGui::SameLine();
    form::beginSegments();
    const char* backgrounds[] = {trn("Dark"), trn("Gray"), trn("Light")};
    for (int i = 0; i < 3; ++i)
        if (form::segment(tr(backgrounds[i]), m_background == i)) m_background = i;
    form::endSegments();

    // Viewport
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::GetContentRegionAvail();
    if (size.x < 8.0f || size.y < 8.0f) {
        ImGui::End();
        return;
    }
    const ImVec2 b(a.x + size.x, a.y + size.y);
    ImGui::InvisibleButton("##viewport", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    if (ImGui::IsItemActive()) {
        const ImVec2 delta = ImGui::GetIO().MouseDelta;
        m_yaw -= delta.x * 0.008f;
        m_pitch = std::clamp(m_pitch + delta.y * 0.008f, -1.45f, 1.45f);
    }
    if (ImGui::IsItemHovered()) {
        const float wheel = ImGui::GetIO().MouseWheel;
        if (wheel != 0.0f) m_distance = std::clamp(m_distance * std::pow(0.88f, wheel), 0.5f, 60.0f);
    }
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(a, b, true);
    const ImU32 backgroundColor[] = {IM_COL32(18, 20, 26, 255), IM_COL32(92, 96, 104, 255), IM_COL32(214, 218, 224, 255)};
    draw->AddRectFilled(a, b, backgroundColor[m_background]);
    const View view = makeView(m_yaw, m_pitch, m_distance, a, b);
    const ImU32 lineColor = m_background == 2 ? IM_COL32(0, 0, 0, 40) : IM_COL32(255, 255, 255, 28);
    const auto line = [&](Vec3 p, Vec3 q, ImU32 color, float width) {
        ImVec2 sp, sq;
        float dp, dq;
        if (view.project(p, sp, dp) && view.project(q, sq, dq)) draw->AddLine(sp, sq, color, width);
    };
    if (m_grid) // 1 m ground grid, 10 m across, at the emitter's height
        for (int i = -5; i <= 5; ++i) {
            line(Vec3{static_cast<float>(i), 0, -5}, Vec3{static_cast<float>(i), 0, 5}, lineColor, i == 0 ? 2.0f : 1.0f);
            line(Vec3{-5, 0, static_cast<float>(i)}, Vec3{5, 0, static_cast<float>(i)}, lineColor, i == 0 ? 2.0f : 1.0f);
        }
    if (d && m_guides) { // start sphere (three circles) and main direction
        const ImU32 guide = IM_COL32(110, 150, 255, 150);
        const float r = std::max(d->fx.radius, 0.0f);
        for (int axis = 0; axis < 3 && r > 0.0f; ++axis)
            for (int i = 0; i < 32; ++i) {
                const float t0 = i * 2.0f * kPi / 32, t1 = (i + 1) * 2.0f * kPi / 32;
                const auto at = [&](float t) {
                    const float c = std::cos(t) * r, s = std::sin(t) * r;
                    return axis == 0 ? Vec3{c, s, 0} : axis == 1 ? Vec3{c, 0, s} : Vec3{0, c, s};
                };
                line(at(t0), at(t1), guide, 1.0f);
            }
        const Vec3 dir = d->fx.direction;
        const float len = std::sqrt(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
        if (len > 1e-4f) line(Vec3{}, Vec3{dir.x / len, dir.y / len, dir.z / len}, IM_COL32(255, 200, 80, 200), 2.0f);
    }
    // Particles in spawn order, like the engine's one draw call (no sorting)
    m_drawn.clear();
    if (d) m_emitter.draw(d->fx, m_drawn);
    for (const Drawn& p : m_drawn) {
        ImVec2 c;
        float depth;
        if (!view.project(p.position, c, depth)) continue;
        const float half = p.size * 0.5f * view.focal / depth;
        if (half < 0.25f) continue;
        SDL_Texture* tex = discTexture(p.softness, p.additive);
        if (!tex) continue;
        const float s = std::sin(p.rotation), co = std::cos(p.rotation);
        ImVec2 q[4];
        const float corners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (int i = 0; i < 4; ++i) {
            const float x = corners[i][0] * co - corners[i][1] * s, y = corners[i][0] * s + corners[i][1] * co;
            q[i] = ImVec2(c.x + x * half, c.y - y * half);
        }
        const float alpha = p.color.a() / 255.0f;
        const ImU32 col = IM_COL32(static_cast<int>(p.color.r() * alpha + 0.5f), static_cast<int>(p.color.g() * alpha + 0.5f),
                                   static_cast<int>(p.color.b() * alpha + 0.5f), p.color.a());
        draw->AddImageQuad(ImTextureRef(static_cast<void*>(tex)), q[0], q[1], q[2], q[3], ImVec2(0, 1), ImVec2(1, 1), ImVec2(1, 0), ImVec2(0, 0), col);
    }
    // Stats
    char stats[96];
    std::snprintf(stats, sizeof(stats), "%s", trf("%d particles", static_cast<int>(m_emitter.sparks().size())).c_str());
    const ImU32 textColor = m_background == 2 ? IM_COL32(0, 0, 0, 160) : IM_COL32(255, 255, 255, 150);
    draw->AddText(ImVec2(a.x + pad, b.y - ImGui::GetTextLineHeight() - pad), textColor, stats);
    if (!d) {
        const char* hint = m_project.empty() ? tr("No project open.") : tr("Select or add an effect.");
        const ImVec2 ts = ImGui::CalcTextSize(hint);
        draw->AddText(ImVec2((a.x + b.x - ts.x) * 0.5f, (a.y + b.y - ts.y) * 0.5f), textColor, hint);
    }
    draw->PopClipRect();
    ImGui::End();
}

void App::drawInspector() {
    if (ImGui::Begin(panelTitle(kIconInspector, "Effect").c_str())) {
        Doc* d = current();
        if (!d) {
            mkkit::emptyState(tr("Select or add an effect."));
            ImGui::End();
            return;
        }
        ImGui::TextUnformatted((std::string("assets/effects/") + d->name + kExtension).c_str());
        if (!d->onDisk) {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", tr("(not saved yet)"));
        }
        if (!d->problems.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, mkkit::warning());
            for (const Problem& p : d->problems) ImGui::TextWrapped("%s", trf("Line %d: %s", p.line, p.message.c_str()).c_str());
            ImGui::PopStyleColor();
            ImGui::TextDisabled("%s", tr("Saving rewrites the file without these lines."));
        }
        std::vector<Doc> before = m_docs; // what undo goes back to if a field changes this frame
        bool changedAny = false;
        const char* group = nullptr;
        for (const Field& f : fields()) {
            if (!group || std::string_view(group) != f.group) {
                group = f.group;
                form::section(tr(group));
            }
            ImGui::PushID(f.key);
            form::label(tr(f.label), tr(f.tooltip));
            void* p = at(d->fx, f);
            bool activated = false, changed = false;
            switch (f.kind) {
            case Kind::UInt: {
                int v = static_cast<int>(*static_cast<uint32_t*>(p));
                changed = form::slider("##v", &v, static_cast<int>(f.lo), static_cast<int>(f.hi), "%d",
                                       ImGuiSliderFlags_Logarithmic);
                activated = ImGui::IsItemActivated();
                if (changed) *static_cast<uint32_t*>(p) = static_cast<uint32_t>(std::max(v, 0));
                break;
            }
            case Kind::Float: {
                float v = *static_cast<float*>(p);
                changed = form::slider("##v", &v, f.lo, f.hi, "%.3g", f.logarithmic ? ImGuiSliderFlags_Logarithmic : 0);
                activated = ImGui::IsItemActivated();
                if (changed) *static_cast<float*>(p) = v;
                break;
            }
            case Kind::Vec3: {
                Vec3& v = *static_cast<Vec3*>(p);
                changed = ImGui::DragFloat3("##v", &v.x, 0.01f, -1.0f, 1.0f, "%.2f");
                activated = ImGui::IsItemActivated();
                break;
            }
            case Kind::Color: {
                Color& c = *static_cast<Color*>(p);
                float v[4] = {c.r() / 255.0f, c.g() / 255.0f, c.b() / 255.0f, c.a() / 255.0f};
                const ImGuiID before = ImGui::GetActiveID();
                changed = mktool::color::edit("##v", v, ImGuiColorEditFlags_AlphaBar, false, tr("Outside sRGB: chroma lowered to fit"));
                activated = changed && before == 0;
                if (changed) {
                    const auto byte = [](float x) { return static_cast<uint8_t>(std::clamp(x, 0.0f, 1.0f) * 255.0f + 0.5f); };
                    c = Color::rgb(byte(v[0]), byte(v[1]), byte(v[2]), byte(v[3]));
                }
                break;
            }
            case Kind::Bool: {
                bool v = *static_cast<bool*>(p);
                changed = mkkit::checkbox("##v", &v);
                if (changed) {
                    activated = true;
                    *static_cast<bool*>(p) = v;
                }
                break;
            }
            }
            (void)activated;
            changedAny |= changed;
            ImGui::PopID();
        }
        // One undo step per drag, typed value or picker session: the state before its first change
        if (changedAny && !m_editOpen) {
            m_history.push(std::move(before));
            m_editOpen = true;
        }
        if (!changedAny && !ImGui::IsAnyItemActive()) m_editOpen = false;
        // Look over life: the color ramp on a checkerboard, and the size line
        form::section(tr("Over its life"));
        const float w = ImGui::GetContentRegionAvail().x, h = 22.0f * form::dpi();
        const ImVec2 a = ImGui::GetCursorScreenPos();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const float cell = h * 0.5f;
        for (int i = 0; i * cell < w; ++i)
            for (int j = 0; j < 2; ++j)
                draw->AddRectFilled(ImVec2(a.x + i * cell, a.y + j * cell), ImVec2(std::min(a.x + (i + 1) * cell, a.x + w), a.y + (j + 1) * cell),
                                    ((i + j) & 1) ? IM_COL32(110, 110, 110, 255) : IM_COL32(70, 70, 70, 255));
        constexpr int kSteps = 24;
        for (int i = 0; i < kSteps; ++i) {
            const Color c0{mixColor(d->fx.colorStart, d->fx.colorEnd, static_cast<float>(i) / kSteps)};
            const Color c1{mixColor(d->fx.colorStart, d->fx.colorEnd, static_cast<float>(i + 1) / kSteps)};
            draw->AddRectFilledMultiColor(ImVec2(a.x + w * i / kSteps, a.y), ImVec2(a.x + w * (i + 1) / kSteps, a.y + h), imColor(c0), imColor(c1), imColor(c1),
                                          imColor(c0));
        }
        ImGui::Dummy(ImVec2(w, h));
        const ImVec2 g = ImGui::GetCursorScreenPos();
        const float gh = 40.0f * form::dpi();
        const float top = std::max({d->fx.sizeStart, d->fx.sizeEnd, 1e-3f});
        draw->AddRectFilled(g, ImVec2(g.x + w, g.y + gh), ImGui::GetColorU32(ImGuiCol_FrameBg), 3.0f);
        draw->AddLine(ImVec2(g.x, g.y + gh - gh * d->fx.sizeStart / top), ImVec2(g.x + w, g.y + gh - gh * d->fx.sizeEnd / top),
                      ImGui::GetColorU32(form::accent()), 2.0f);
        ImGui::Dummy(ImVec2(w, gh));
        ImGui::TextDisabled("%s", trf("Size %.2f m to %.2f m over %.2f s", d->fx.sizeStart, d->fx.sizeEnd, d->fx.lifetime).c_str());
    }
    ImGui::End();
}

void App::drawNameDialog() {
    if (m_nameOpen) ImGui::OpenPopup("###name");
    const char* heading = m_nameDuplicate ? tr("Duplicate effect") : tr("New effect");
    if (ImGui::BeginPopupModal((std::string(heading) + "###name").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(tr("Name (letters, digits, _ and -):"));
        if (std::exchange(m_nameFocus, false)) ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(260.0f * form::dpi());
        ImGui::InputText("##name", m_name, sizeof(m_name));
        const std::string name = m_name;
        const bool taken = std::any_of(m_docs.begin(), m_docs.end(), [&](const Doc& d) { return d.name == name; });
        const bool ok = validName(name) && !taken;
        if (taken) ImGui::TextDisabled("%s", tr("An effect has this name."));
        else if (!validName(name)) ImGui::TextDisabled("%s", tr("Use letters, digits, _ and - only."));
        ImGui::BeginDisabled(!ok);
        const bool create = mkkit::actionButton(kIconAdd, tr("Create"), {.primary = true, .iconFont = iconFont}) || (ok && mkkit::confirmPressed());
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (mkkit::actionButton(kIconCancel, tr("Cancel"), {.iconFont = iconFont}) || mkkit::cancelPressed()) {
            m_nameOpen = false;
            ImGui::CloseCurrentPopup();
        } else if (create) {
            beforeEdit();
            Doc doc;
            doc.name = name;
            if (m_nameDuplicate && current()) doc.fx = current()->fx;
            m_docs.push_back(doc);
            std::sort(m_docs.begin(), m_docs.end(), [](const Doc& x, const Doc& y) { return x.name < y.name; });
            for (int i = 0; i < static_cast<int>(m_docs.size()); ++i)
                if (m_docs[static_cast<size_t>(i)].name == name) m_selected = i;
            m_notices.add(trf("Added %s (save to write the file)", name.c_str()));
            m_nameOpen = false;
            play();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void App::drawQuitDialog() {
    if (!m_quitAsked) return;
    if (!anyDirty()) {
        m_quitConfirmed = true;
        return;
    }
    ImGui::OpenPopup("###unsaved");
    if (ImGui::BeginPopupModal((std::string(tr("Unsaved changes")) + "###unsaved").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted(tr("Save the changed effects?"));
        for (const Doc& d : m_docs)
            if (d.dirty()) ImGui::BulletText("%s", (d.name + kExtension).c_str());
        if (mkkit::actionButton(kIconSave, tr("Save"), {.primary = true, .iconFont = iconFont})) {
            if (saveAll()) m_quitConfirmed = true;
        }
        ImGui::SameLine();
        if (mkkit::actionButton(kIconDiscard, tr("Don't save"), {.iconFont = iconFont})) m_quitConfirmed = true;
        ImGui::SameLine();
        if (mkkit::actionButton(kIconCancel, tr("Cancel"), {.iconFont = iconFont}) || mkkit::cancelPressed()) {
            m_quitAsked = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

} // namespace mkfx::tool

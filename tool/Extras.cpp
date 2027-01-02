// The picture library beside an emitter's picture, resizing and retiming a whole effect, and baking it into a flipbook
#include "App.h"
#include "Bake.h"
#include "Library.h"
#include "Strings.h"
#include "Transform.h"

#include <mkcontract/Files.h>
#include <mkkit/Controls.h>
#include <mkkit/Form.h>
#include <mkkit/Style.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>

namespace mkfx::tool {
namespace form = mktool::form;
namespace {

constexpr const char* kIconLibrary = "\xEF\x92\x88"; // image
constexpr const char* kIconApply = "\xEF\x8A\x94";   // checkmark
constexpr const char* kIconCancel = "\xEF\x8D\xA9";  // dismiss

} // namespace

void App::addPictures(const Effect& fx) {
    std::vector<std::string> written;
    std::string error;
    if (m_project.empty()) return;
    if (!addLibraryPictures(m_project, fx, written, error)) m_notices.add(trf("Cannot write %s", error.c_str()), true);
    else if (!written.empty()) m_notices.add(trf("Added %d picture(s) to assets/textures/mkfx", static_cast<int>(written.size())));
}

SDL_Texture* App::libraryThumb(const std::string& id) {
    const auto [at, isNew] = m_libraryThumbs.try_emplace(id, nullptr);
    if (!isNew || !renderer) return at->second;
    const Image image = drawLibraryPicture(id);
    SDL_Texture* t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, static_cast<int>(image.width), static_cast<int>(image.height));
    if (!t) return nullptr;
    SDL_UpdateTexture(t, nullptr, image.rgba.data(), static_cast<int>(image.width * 4));
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    return at->second = t;
}

bool App::pictureLibrary(Emitter& emitter) {
    if (mkkit::iconButton(kIconLibrary, tr("Built-in pictures"), {.iconFont = iconFont})) ImGui::OpenPopup("##library");
    if (!ImGui::BeginPopup("##library")) return false;
    bool changed = false;
    const float dpi = form::dpi(), side = 64.0f * dpi;
    int i = 0;
    for (const LibraryPicture& p : libraryPictures()) {
        if (i++ % 4) ImGui::SameLine();
        ImGui::PushID(p.id);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const bool picked = ImGui::Selectable("##p", emitter.texture == libraryFile(p.id), 0, ImVec2(side, side));
        ImGui::SetItemTooltip("%s", tr(p.name));
        ImDrawList& draw = *ImGui::GetWindowDrawList();
        draw.AddRectFilled(at, ImVec2(at.x + side, at.y + side), IM_COL32(18, 20, 26, 255), 4.0f * dpi);
        if (SDL_Texture* t = libraryThumb(p.id)) { // a flipbook shows one of its middle cells
            const ImVec2 cell(1.0f / static_cast<float>(p.columns), 1.0f / static_cast<float>(p.rows));
            const ImVec2 uv(p.columns > 1 ? cell.x : 0.0f, p.rows > 1 ? cell.y : 0.0f);
            draw.AddImage(ImTextureRef(static_cast<void*>(t)), at, ImVec2(at.x + side, at.y + side), uv, ImVec2(uv.x + cell.x, uv.y + cell.y));
        }
        ImGui::PopID();
        if (picked) {
            emitter.texture = libraryFile(p.id);
            emitter.columns = p.columns, emitter.rows = p.rows;
            Effect only;
            only.emitters = {emitter};
            only.emitters[0].draw = Draw::Sprite;
            addPictures(only);
            changed = true;
            ImGui::CloseCurrentPopup();
        }
    }
    ImGui::EndPopup();
    return changed;
}

void App::drawTransformDialog() {
    if (!m_transformOpen) return;
    Doc* d = current();
    ImGui::OpenPopup("###transform");
    if (!ImGui::BeginPopupModal((std::string(tr("Resize or retime")) + "###transform").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextUnformatted(tr("Changes every emitter of the effect at once."));
    form::label(tr("Size"), tr("Lengths, speeds and forces alike: the effect looks the same, only larger or smaller"));
    form::slider("##size", &m_size, 0.1f, 10.0f, "x %.2f", ImGuiSliderFlags_Logarithmic);
    form::label(tr("Speed"), tr("How fast it plays: 0.5 is half as fast and takes twice as long"));
    form::slider("##speed", &m_speed, 0.1f, 10.0f, "x %.2f", ImGuiSliderFlags_Logarithmic);
    if (d && std::any_of(d->fx.emitters.begin(), d->fx.emitters.end(), [](const Emitter& e) { return !e.graph.nodes.empty(); }))
        ImGui::TextDisabled("%s", tr("Numbers in node graphs stay as they are: change those by hand."));
    const bool apply = mkkit::actionButton(kIconApply, tr("Apply"), {.primary = true, .iconFont = iconFont}) || mkkit::confirmPressed();
    ImGui::SameLine();
    const bool cancel = mkkit::actionButton(kIconCancel, tr("Cancel"), {.iconFont = iconFont}) || mkkit::cancelPressed();
    if (apply && d && (m_size != 1.0f || m_speed != 1.0f)) {
        beforeEdit();
        resize(d->fx, m_size);
        retime(d->fx, m_speed);
        play();
    }
    if (apply || cancel) m_transformOpen = false, ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void App::askBake() {
    Doc* d = current();
    if (!d) return;
    m_bakeOpen = true;
    std::snprintf(m_bakeName, sizeof(m_bakeName), "%s", (d->name.substr(d->name.rfind('/') + 1) + "_baked").c_str());
}

void App::drawBakeDialog() {
    if (!m_bakeOpen) return;
    Doc* d = current();
    ImGui::OpenPopup("###bake");
    if (!ImGui::BeginPopupModal((std::string(tr("Bake to flipbook")) + "###bake").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextUnformatted(tr("Draws the effect from the front into one picture with transparency, a cell per moment."));
    form::label(tr("Columns"));
    form::slider("##columns", &m_bakeColumns, 1, 8, "%d");
    form::label(tr("Rows"));
    form::slider("##rows", &m_bakeRows, 1, 8, "%d");
    form::label(tr("Cell size"), tr("Pixels of one cell, on each side"));
    form::slider("##cell", &m_bakeCell, 64, 512, "%d");
    form::label(tr("Name"), tr("The picture is assets/textures/<name>.png"));
    ImGui::InputText("##name", m_bakeName, sizeof(m_bakeName));
    const bool ok = d && validEffectName(m_bakeName);
    ImGui::BeginDisabled(!ok);
    const bool apply = mkkit::actionButton(kIconApply, tr("Bake"), {.primary = true, .iconFont = iconFont}) || (ok && mkkit::confirmPressed());
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool cancel = mkkit::actionButton(kIconCancel, tr("Cancel"), {.iconFont = iconFont}) || mkkit::cancelPressed();
    if (apply) {
        if (!std::exchange(m_viewTried, true) && m_view.init(m_viewWhy)) m_view.setProject(m_project);
        BakeJob job;
        job.project = m_project, job.effect = previewed(*d);
        job.columns = static_cast<uint32_t>(m_bakeColumns), job.rows = static_cast<uint32_t>(m_bakeRows), job.cell = static_cast<uint32_t>(m_bakeCell);
        addPictures(job.effect);
        Baked baked;
        std::string error;
        const std::string file = std::string("textures/") + m_bakeName + ".png";
        const std::string path = mkcontract::joinPath(m_project, "assets/" + file);
        std::error_code ec;
        std::filesystem::create_directories(mkcontract::pathOf(path).parent_path(), ec);
        if (!m_view.ready()) m_notices.add(trf("Baking needs the game's renderer: %s", m_viewWhy.c_str()), true);
        else if (!bake(m_view, job, baked, error) || (!saveImage(path, baked.image) && !(error = path).empty()))
            m_notices.add(trf("Cannot bake: %s", error.c_str()), true);
        else {
            m_notices.add(trf("Saved %s: %d x %d cells over %.2f s, %.2f m wide", file.c_str(), m_bakeColumns, m_bakeRows,
                              static_cast<double>(baked.seconds), static_cast<double>(baked.size)));
            clearPictures();
        }
    }
    if (apply || cancel) m_bakeOpen = false, ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace mkfx::tool

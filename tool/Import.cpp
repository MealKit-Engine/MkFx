// Pictures from outside the project for an emitter: one as it is, or the frames of an animation packed into a flipbook (Images.h packFiles)
#include "App.h"
#include "ProjectFiles.h"
#include "Strings.h"

#include <mkcontract/Files.h>
#include <mkkit/Controls.h>
#include <mkkit/Form.h>
#include <mkkit/Style.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <utility>

namespace mkfx::tool {
namespace form = mktool::form;
namespace fs = std::filesystem;
namespace {

constexpr const char* kIconImport = "\xEF\x85\x99"; // arrow_import
constexpr const char* kIconCancel = "\xEF\x8D\xA9"; // dismiss
constexpr const char* kFolderOfPictures = "textures/";

} // namespace

void App::browsePictures() { m_pictureDialog.openFiles(window, {{"PNG, JPG, TGA, BMP", "png;jpg;jpeg;tga;bmp"}}, true); }

// Files dropped on the window, from the file manager or an asset from another tool (mkkit/AssetDrag.h)
void App::onEvent(const SDL_Event& event) {
    if (event.type == SDL_EVENT_DROP_BEGIN) m_dropping.clear();
    if (event.type == SDL_EVENT_DROP_FILE && event.drop.data) m_dropping.emplace_back(event.drop.data);
    if (event.type == SDL_EVENT_DROP_COMPLETE && !m_dropping.empty()) takeDropped(std::exchange(m_dropping, {}));
}

// The project's pictures, models and effects: onto an emitter, or over to another tool
void App::drawAssets() {
    bool* open = m_shell.dock.panel("Assets");
    if (!open) return;
    m_shell.dock.firstBeside("Effects");
    if (ImGui::Begin(panelTitle(nullptr, "Assets").c_str(), open, ImGuiWindowFlags_NoFocusOnAppearing)) {
        const mkkit::AssetPicker::Result r = m_assets.draw();
        if (r.opened) takeDropped({mkcontract::joinPath(mkcontract::joinPath(m_project, "assets"), r.opened->path)});
    }
    ImGui::End();
}

void App::takeDropped(std::vector<std::string> files) {
    if (files.size() == 1) {
        const std::string assets = mkcontract::normalizeDirectory(mkcontract::joinPath(m_project, "assets"));
        const std::string file = mkcontract::utf8Of(mkcontract::pathOf(files.front()).lexically_normal());
        const bool inside = !m_project.empty() && file.size() > assets.size() + 1 && mkcontract::sameDirectory(file.substr(0, assets.size()), assets);
        std::string asset = inside ? file.substr(assets.size() + 1) : std::string();
        std::replace(asset.begin(), asset.end(), '\\', '/');
        if (mkkit::hasExtension(file, {kExtension})) {
            const std::string folder = mkcontract::utf8Of(mkcontract::pathOf(file).parent_path());
            if (inside) select(file);
            else m_notices.add(trf("That effect isn't in this project: %s", folder.c_str()), true);
            return;
        }
        // An asset of this project goes into the selected emitter as it is
        if (inside && current() && m_emitter >= 0 && m_emitter < static_cast<int>(current()->fx.emitters.size())) {
            Emitter& e = current()->fx.emitters[static_cast<size_t>(m_emitter)];
            const bool picture = mkkit::hasExtension(asset, {".png"}), model = mkkit::hasExtension(asset, {".glb", ".gltf"});
            if (picture || model) {
                beforeEdit();
                (picture ? e.texture : e.model) = asset;
                if (model) e.draw = Draw::Mesh;
                m_notices.add(e.name + ": " + asset);
                return;
            }
        }
    }
    std::erase_if(files, [](const std::string& f) { return !mkkit::hasExtension(f, {std::begin(kImageKinds), std::end(kImageKinds)}); });
    if (files.empty()) m_notices.add(tr("Drop pictures, a model or an effect"), true);
    else if (!current() || current()->fx.emitters.empty()) m_notices.add(tr("Select an effect first: the pictures go into its emitter"), true);
    else importPictures(std::move(files));
}

void App::importPictures(std::vector<std::string> files) {
    if (files.empty() || !current() || current()->fx.emitters.empty()) return;
    m_import = std::move(files);
    m_importOpen = true;
    m_importColumns = m_importCell = 0, m_importBlack = false;
    std::snprintf(m_importName, sizeof(m_importName), "%s", pictureName(m_import).c_str());
    packImport();
}

void App::packImport() {
    m_packError.clear();
    m_packed = {};
    PackOptions options;
    options.columns = static_cast<uint32_t>(std::max(m_importColumns, 0)), options.cell = static_cast<uint32_t>(std::max(m_importCell, 0));
    options.blackIsClear = m_importBlack;
    packFiles(m_import, options, m_packed, m_packError);
    if (m_packedTexture) SDL_DestroyTexture(std::exchange(m_packedTexture, nullptr));
    if (m_packed.image.empty() || !renderer) return;
    m_packedTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, static_cast<int>(m_packed.image.width), static_cast<int>(m_packed.image.height));
    if (m_packedTexture) SDL_UpdateTexture(m_packedTexture, nullptr, m_packed.image.rgba.data(), static_cast<int>(m_packed.image.width * 4)), SDL_SetTextureBlendMode(m_packedTexture, SDL_BLENDMODE_BLEND);
}

void App::drawImportDialog() {
    if (!m_importOpen) return;
    Doc* d = current();
    const bool there = d && !d->fx.emitters.empty();
    ImGui::OpenPopup("###import");
    if (!ImGui::BeginPopupModal((std::string(tr("Import pictures")) + "###import").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    const float dpi = form::dpi(), side = 260.0f * dpi;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(side, side));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(at, ImVec2(at.x + side, at.y + side), IM_COL32(18, 20, 26, 255));
    if (m_packedTexture) {
        const float w = static_cast<float>(m_packed.image.width), h = static_cast<float>(m_packed.image.height), s = side / std::max(w, h);
        const ImVec2 a(at.x + (side - w * s) * 0.5f, at.y + (side - h * s) * 0.5f), b(a.x + w * s, a.y + h * s);
        draw->AddImage(ImTextureRef(static_cast<void*>(m_packedTexture)), a, b);
        for (uint32_t i = 1; i < m_packed.columns; ++i) {
            const float x = a.x + w * s * static_cast<float>(i) / static_cast<float>(m_packed.columns);
            draw->AddLine(ImVec2(x, a.y), ImVec2(x, b.y), IM_COL32(255, 255, 255, 60));
        }
        for (uint32_t i = 1; i < m_packed.rows; ++i) {
            const float y = a.y + h * s * static_cast<float>(i) / static_cast<float>(m_packed.rows);
            draw->AddLine(ImVec2(a.x, y), ImVec2(b.x, y), IM_COL32(255, 255, 255, 60));
        }
    }
    ImGui::PushTextWrapPos(at.x - ImGui::GetWindowPos().x + side);
    if (!m_packError.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, mkkit::warning());
        ImGui::TextUnformatted(m_packError.c_str());
        ImGui::PopStyleColor();
    } else ImGui::TextDisabled("%s", trf("%u x %u pixels, columns %u, rows %u", m_packed.image.width, m_packed.image.height, m_packed.columns, m_packed.rows).c_str());
    if (const uint32_t empty = m_packed.columns * m_packed.rows - m_packed.cells)
        ImGui::TextDisabled("%s", trf("The last %u cell(s) are empty and are shown too: other columns can avoid it.", empty).c_str());
    ImGui::PopTextWrapPos();
    bool again = false;
    const auto row = [&](const char* name, const char* tooltip) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(name);
        if (tooltip) ImGui::SetItemTooltip("%s", tooltip);
        ImGui::SameLine(110.0f * dpi);
        ImGui::SetNextItemWidth(at.x + side - ImGui::GetCursorScreenPos().x);
    };
    if (m_import.size() > 1) {
        row(tr("Columns"), tr("Pictures beside each other (0: as square as it gets)"));
        again |= form::slider("##columns", &m_importColumns, 0, 16);
        row(tr("Cell size"), tr("The longer side of a picture in pixels (0: as it is)"));
        again |= form::slider("##cell", &m_importCell, 0, 1024);
    }
    again |= mkkit::checkbox(tr("Black is see-through"), &m_importBlack);
    ImGui::SetItemTooltip("%s", tr("For pictures drawn on black: the darker, the more see-through"));
    if (again) packImport();
    row(tr("Name"), tr("The picture is written to assets/textures"));
    ImGui::InputText("##name", m_importName, sizeof(m_importName));
    const std::string file = std::string(kFolderOfPictures) + m_importName + ".png", path = mkcontract::joinPath(m_project, "assets/" + file);
    const bool valid = validName(m_importName);
    if (!valid) ImGui::TextDisabled("%s", tr("Use letters, digits, _ and - only."));
    else if (mkcontract::pathExists(path)) {
        ImGui::PushStyleColor(ImGuiCol_Text, mkkit::warning());
        ImGui::TextUnformatted(tr("A picture has this name: it is replaced."));
        ImGui::PopStyleColor();
    }
    ImGui::BeginDisabled(!valid || !there || m_packed.image.empty());
    const bool yes = mkkit::actionButton(kIconImport, tr("Import"), {.primary = true, .iconFont = iconFont}) || (valid && there && !m_packed.image.empty() && mkkit::confirmPressed());
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool no = mkkit::actionButton(kIconCancel, tr("Cancel"), {.iconFont = iconFont}) || mkkit::cancelPressed();
    if (yes && !no) {
        std::error_code ec;
        fs::create_directories(mkcontract::pathOf(path).parent_path(), ec);
        if (saveImage(path, m_packed.image)) {
            beforeEdit();
            Emitter& e = d->fx.emitters[static_cast<size_t>(std::clamp(m_emitter, 0, static_cast<int>(d->fx.emitters.size()) - 1))];
            e.texture = file, e.columns = m_packed.columns, e.rows = m_packed.rows;
            clearPictures();
            m_thumbs.clear();
            m_notices.add(trf("Imported %s", ("assets/" + file).c_str()));
        } else m_notices.add(trf("Cannot write %s", path.c_str()), true);
    }
    if (yes || no) {
        m_importOpen = false;
        m_import.clear(), m_packed = {};
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

} // namespace mkfx::tool

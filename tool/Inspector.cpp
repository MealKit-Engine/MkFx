// The [Effect] panel: the emitters of the selected effect, its parameters, and the fields of the selected emitter
#include "App.h"
#include "Strings.h"

#include <mkkit/Controls.h>
#include <mkkit/Form.h>
#include <mkkit/List.h>
#include <mkkit/Style.h>

#include <algorithm>
#include <cstdio>
#include <string_view>
#include <utility>

namespace mkfx::tool {
namespace form = mktool::form;
namespace {

constexpr const char* kIconInspector = "\xEE\xA2\xBD"; // panel_right: Effect (inspector)
constexpr const char* kIconAdd = "\xEF\x84\x89";       // add
constexpr const char* kIconCopy = "\xEF\x8C\xAB";      // copy: duplicate
constexpr const char* kIconRemove = "\xEE\xAF\x90";    // subtract: remove from a list
constexpr const char* kIconUp = "\xEF\x86\x9B";        // arrow_up
constexpr const char* kIconDown = "\xEF\x85\x88";      // arrow_down

// The words of Kind::Choice fields on screen (mkfx/Effect.cpp has the words in the file)
constexpr std::pair<const char*, const char*> kChoiceLabels[] = {{"add", trn("Add (glow)")}, {"alpha", trn("Alpha (cover)")}};
const char* choiceLabel(const char* word) {
    for (const auto& [key, label] : kChoiceLabels)
        if (std::string_view(key) == word) return tr(label);
    return word;
}

} // namespace

bool App::drawEmitters(Effect& fx) {
    bool changed = false;
    std::vector<Emitter>& list = fx.emitters;
    form::section(tr("Emitters"));
    // Edits of the list run after it is drawn
    enum class Do { Nothing, Add, Duplicate, Remove, Up, Down } what = Do::Nothing;
    const int count = static_cast<int>(list.size());
    const auto item = [&](const char* glyph, const char* name, Do action, bool enabled) {
        ImGui::BeginDisabled(!enabled);
        if (mkkit::iconButton(glyph, tr(name), {.iconFont = iconFont})) what = action;
        ImGui::EndDisabled();
        ImGui::SameLine();
    };
    item(kIconAdd, trn("Add emitter"), Do::Add, true);
    item(kIconCopy, trn("Duplicate emitter"), Do::Duplicate, count > 0);
    item(kIconRemove, trn("Remove emitter"), Do::Remove, count > 0);
    item(kIconUp, trn("Move up (drawn earlier, behind)"), Do::Up, m_emitter > 0);
    item(kIconDown, trn("Move down (drawn later, in front)"), Do::Down, m_emitter + 1 < count);
    ImGui::NewLine();
    for (int i = 0; i < count; ++i) {
        const Emitter& e = list[static_cast<size_t>(i)];
        ImGui::PushID(i);
        Effect alone; // its picture without the others
        alone.params = fx.params;
        alone.emitters = {e};
        if (mkkit::listRow({.id = "emitter", .name = e.name, .detail = effectDetail(alone),
                            .picture = [&](ImDrawList& draw, ImVec2 min, float size) { effectPicture(draw, min, size, "?e" + std::to_string(i), alone); },
                            .selected = i == m_emitter}))
            m_emitter = i;
        if (ImGui::BeginPopupContextItem("##emitterctx")) {
            m_emitter = i;
            const auto entry = [&](const char* name, Do action, bool enabled) {
                if (ImGui::MenuItem(tr(name), nullptr, false, enabled)) what = action;
            };
            entry(trn("Duplicate emitter"), Do::Duplicate, true);
            entry(trn("Remove emitter"), Do::Remove, true);
            entry(trn("Move up (drawn earlier, behind)"), Do::Up, i > 0);
            entry(trn("Move down (drawn later, in front)"), Do::Down, i + 1 < count);
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    const size_t at = static_cast<size_t>(m_emitter);
    switch (what) {
    case Do::Nothing: return changed;
    case Do::Add:
    case Do::Duplicate: {
        Emitter e = what == Do::Duplicate ? list[at] : Emitter{};
        e.name = freeEmitterName(fx, what == Do::Duplicate ? e.name : "emitter");
        list.insert(count ? list.begin() + m_emitter + 1 : list.end(), std::move(e));
        m_emitter = count ? m_emitter + 1 : 0;
        break;
    }
    case Do::Remove:
        list.erase(list.begin() + m_emitter);
        m_emitter = std::max(std::min(m_emitter, count - 2), 0);
        break;
    case Do::Up: std::swap(list[at], list[at - 1]), --m_emitter; break;
    case Do::Down: std::swap(list[at], list[at + 1]), ++m_emitter; break;
    }
    m_picked = {};
    return true;
}

bool App::drawParams(Effect& fx) {
    std::string summary;
    for (const Param& p : fx.params) summary += (summary.empty() ? "" : ", ") + p.name;
    if (!form::foldSection(tr("Parameters"), summary.empty() ? tr("none") : summary.c_str())) return false;
    bool changed = false;
    int remove = -1;
    for (int i = 0; i < static_cast<int>(fx.params.size()); ++i) {
        Param& p = fx.params[static_cast<size_t>(i)];
        ImGui::PushID(i);
        const float width = form::label(p.name.c_str(), tr("Its value unless the game sets another"));
        ImGui::SetNextItemWidth(std::max(width - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x, 1.0f));
        if (p.isColor) changed |= colorField("##v", p.color);
        else if (p.lo < p.hi) changed |= form::slider("##v", &p.value, p.lo, p.hi, "%.3g");
        else changed |= ImGui::DragFloat("##v", &p.value, 0.01f, 0.0f, 0.0f, "%.3g");
        ImGui::SameLine();
        if (mkkit::iconButton(kIconRemove, tr("Remove parameter"), {.iconFont = iconFont})) remove = i;
        if (!p.isColor) {
            const float half = (form::label(tr("Range"), tr("Lowest and highest value of the slider (both the same: none)")) - ImGui::GetStyle().ItemInnerSpacing.x) * 0.5f;
            ImGui::SetNextItemWidth(half);
            changed |= ImGui::DragFloat("##lo", &p.lo, 0.01f, 0.0f, 0.0f, "%.3g");
            ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
            ImGui::SetNextItemWidth(half);
            changed |= ImGui::DragFloat("##hi", &p.hi, 0.01f, 0.0f, 0.0f, "%.3g");
            p.hi = std::max(p.hi, p.lo);
        }
        ImGui::PopID();
    }
    if (remove >= 0) {
        const std::string name = fx.params[static_cast<size_t>(remove)].name;
        fx.params.erase(fx.params.begin() + remove);
        for (Emitter& e : fx.emitters) std::erase_if(e.bindings, [&](const Binding& b) { return b.param == name; });
        changed = true;
    }
    form::label(tr("New parameter"), tr("A value of the effect a game can set by name. Pick it in a field's menu to multiply the field by it."));
    ImGui::InputTextWithHint("##param", tr("name"), m_paramName, sizeof(m_paramName));
    const bool ok = validName(m_paramName) && !findParam(fx, m_paramName);
    const auto add = [&](const char* label, bool color) {
        ImGui::BeginDisabled(!ok);
        if (mkkit::actionButton(kIconAdd, tr(label), {.iconFont = iconFont})) {
            Param p;
            p.name = m_paramName;
            p.isColor = color;
            if (!color) p.lo = 0.0f, p.hi = 2.0f;
            fx.params.push_back(std::move(p));
            m_paramName[0] = 0;
            changed = true;
        }
        ImGui::EndDisabled();
    };
    add(trn("Add number"), false);
    form::sameLineIfFits(mkkit::actionButtonWidth(kIconAdd, tr("Add color"), {.iconFont = iconFont}));
    add(trn("Add color"), true);
    return changed;
}

bool App::drawFields(Effect& fx, const std::string& effect) {
    Emitter& e = fx.emitters[static_cast<size_t>(m_emitter)];
    bool changed = false;
    form::section(e.name.c_str());
    // Its name: taken over when the field is left, so that half a word never names it
    const std::string naming = effect + "." + e.name;
    if (m_naming != naming) m_naming = naming, std::snprintf(m_emitterName, sizeof(m_emitterName), "%s", e.name.c_str());
    form::label(tr("Name"));
    ImGui::InputText("##name", m_emitterName, sizeof(m_emitterName));
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        const std::string name = m_emitterName;
        if (validName(name) && freeEmitterName(fx, name) == name) e.name = name, changed = true;
        else if (name != e.name) m_notices.warn(tr("An emitter's name has letters, digits, _ and - and is there once."));
        m_naming.clear();
    }
    const char* group = nullptr;
    for (const Field& f : fields()) {
        if (!group || std::string_view(group) != f.group) form::section(tr(group = f.group));
        const std::string of = effect + "." + e.name + "." + f.key;
        ImGui::PushID(f.key);
        switch (f.kind) {
        case Kind::UInt:
        case Kind::Float: changed |= numberRow(e, f, fx, iconFont); break;
        case Kind::Curve: changed |= curveRows(e, f, of, m_picked, fx, iconFont); break;
        case Kind::Gradient: changed |= gradientRows(e, f, of, m_picked, fx, iconFont); break;
        case Kind::Vec3:
            form::label(tr(f.label), tr(f.tooltip));
            changed |= ImGui::DragFloat3("##v", &static_cast<Vec3*>(at(e, f))->x, 0.01f, f.lo, f.hi, "%.2f");
            break;
        case Kind::Choice: {
            form::label(tr(f.label), tr(f.tooltip));
            uint32_t& v = *static_cast<uint32_t*>(at(e, f));
            if (ImGui::BeginCombo("##v", choiceLabel(f.choices[std::min<size_t>(v, f.choices.size() - 1)]))) {
                for (uint32_t i = 0; i < f.choices.size(); ++i)
                    if (ImGui::Selectable(choiceLabel(f.choices[i]), i == v)) v = i, changed = true;
                ImGui::EndCombo();
            }
            break;
        }
        }
        ImGui::PopID();
    }
    return changed;
}

void App::drawInspector() {
    bool* open = m_shell.dock.panel("Effect"); // nullptr: closed
    if (!open) return;
    if (ImGui::Begin(panelTitle(kIconInspector, "Effect").c_str(), open)) {
        Doc* d = current();
        if (!d) {
            mkkit::emptyState(tr("Select or add an effect."));
            ImGui::End();
            return;
        }
        if (m_emitterOf != d->name) m_emitterOf = d->name, m_emitter = 0, m_picked = {};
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
        std::vector<Doc> before = m_docs; // what undo goes back to if something changes this frame
        m_emitter = std::clamp(m_emitter, 0, std::max(static_cast<int>(d->fx.emitters.size()) - 1, 0)); // an undo step may have taken some
        bool changed = drawEmitters(d->fx);
        changed |= drawParams(d->fx);
        if (!d->fx.emitters.empty()) changed |= drawFields(d->fx, d->name);
        // One undo step per drag, typed value or picker session: the state before its first change
        if (changed && !m_editOpen) {
            m_history.push(std::move(before));
            m_editOpen = true;
        }
        if (!changed && !ImGui::IsAnyItemActive()) m_editOpen = false;
    }
    ImGui::End();
}

} // namespace mkfx::tool

// The [Effect] panel: the emitters of the selected effect, its parameters, and the fields of the selected emitter
#include "App.h"
#include "ProjectFiles.h"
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
constexpr const char* kIconImport = "\xEF\x85\x99";    // arrow_import
constexpr const char* kIconUp = "\xEF\x86\x9B";        // arrow_up
constexpr const char* kIconDown = "\xEF\x85\x88";      // arrow_down

// The words of Kind::Choice fields on screen (mkfx/Effect.cpp has the words in the file)
constexpr std::pair<const char*, const char*> kChoiceLabels[] = {
    {"add", trn("Add (glow)")}, {"alpha", trn("Alpha (cover)")}, {"no", trn("No")}, {"yes", trn("Yes")},
    {"birth", trn("When it is born")}, {"death", trn("When it is gone")}, {"collision", trn("When it hits something")},
    {"sphere", trn("Sphere")}, {"cone", trn("Cone")}, {"box", trn("Box")}, {"ring", trn("Ring")}, {"edge", trn("Edge")}, {"mesh", trn("Model surface")},
    {"multiply", trn("Multiply (darken)")}, {"sprite", trn("Facing the camera")}, {"stretched", trn("Stretched")}, {"ribbon", trn("Ribbon")}, {"beam", trn("Beam")},
    {"distortion", trn("Distortion")}, {"distance", trn("Nearer to the camera")}, {"first", trn("The first")}, {"random", trn("By chance")},
    {"tumble", trn("Tumbling")}, {"fixed", trn("Fixed")}, {"velocity", trn("Along its way")},
    {"world", trn("World")}, {"camera", trn("To the camera")}, {"flat", trn("Flat")}, {"local", trn("Local")}, {"none", trn("Nothing")}, {"floor", trn("Floor")},
};
const char* choiceLabel(const char* word, std::string_view field) {
    if (field == "draw" && std::string_view(word) == "mesh") return tr("Model");
    if (field == "sort" && std::string_view(word) == "birth") return tr("Born later");
    for (const auto& [key, label] : kChoiceLabels)
        if (std::string_view(key) == word) return tr(label);
    return word;
}

// A field that differs from where it came from: the base's emitter, else the engine's defaults
bool differs(const Emitter& e, const Emitter& from, const Field& f) { return formatValue(e, f) != formatValue(from, f); }

void resetField(Emitter& e, const Emitter& from, const Field& f) {
    const auto take = [&]<class T>(T*) { *static_cast<T*>(at(e, f)) = *static_cast<const T*>(at(from, f)); };
    switch (f.kind) {
    case Kind::UInt:
    case Kind::Choice: take(static_cast<uint32_t*>(nullptr)); break;
    case Kind::Float: take(static_cast<float*>(nullptr)); break;
    case Kind::Vec3: take(static_cast<Vec3*>(nullptr)); break;
    case Kind::Curve: take(static_cast<Curve*>(nullptr)); break;
    case Kind::Gradient: take(static_cast<Gradient*>(nullptr)); break;
    case Kind::Text: take(static_cast<std::string*>(nullptr)); break;
    case Kind::Bursts: take(static_cast<std::vector<Burst>*>(nullptr)); break;
    case Kind::Colliders: take(static_cast<std::vector<Collider>*>(nullptr)); break;
    case Kind::Graph: take(static_cast<Graph*>(nullptr)); break;
    }
    const std::string* param = boundParam(from, f.key);
    bindParam(e, f.key, param ? std::string_view(*param) : std::string_view());
}

// What a change of a field of `from` does to another selected emitter: the same value. Of three numbers, only the ones that moved (`was`)
void carry(const Emitter& from, Emitter& to, const Field& f, Vec3 was) {
    if (std::string_view(f.key) == "from" && from.from == to.name) return; // it would play itself
    if (f.kind != Kind::Vec3) {
        resetField(to, from, f);
        return;
    }
    const Vec3 &now = *static_cast<const Vec3*>(at(from, f));
    Vec3& other = *static_cast<Vec3*>(at(to, f));
    if (now.x != was.x) other.x = now.x;
    if (now.y != was.y) other.y = now.y;
    if (now.z != was.z) other.z = now.z;
}

// The mark of a changed value, in the gutter left of its row. True when clicked
bool resetMark(float gutter, const std::string& from) {
    const ImVec2 row = ImGui::GetCursorScreenPos(), size(gutter, ImGui::GetFrameHeight());
    ImGui::SetCursorScreenPos(ImVec2(row.x - gutter, row.y));
    const bool clicked = ImGui::InvisibleButton("##reset", size);
    const bool hovered = ImGui::IsItemHovered();
    const ImVec2 middle(row.x - gutter * 0.6f, row.y + size.y * 0.5f);
    ImGui::GetWindowDrawList()->AddCircleFilled(middle, gutter * (hovered ? 0.42f : 0.25f), ImGui::GetColorU32(form::accent()));
    if (hovered) ImGui::SetTooltip("%s", trf("Changed. Click to set it back: %s", from.c_str()).c_str());
    ImGui::SetCursorScreenPos(row);
    return clicked;
}

// Case doesn't matter (ASCII; other letters as they are)
bool contains(std::string_view text, std::string_view part) {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
    return std::search(text.begin(), text.end(), part.begin(), part.end(), [&](char a, char b) { return lower(a) == lower(b); }) != text.end();
}

} // namespace

// What the whole effect has: where it starts from, tags, and what happens when there is too much of it
bool App::drawEffectFields(Doc& doc) {
    Effect& fx = doc.fx;
    bool changed = false;
    form::label(tr("Starts from"), tr("Another effect: this one has all of it, and keeps only what you change here. An edit of the other one shows here too."));
    if (ImGui::BeginCombo("##base", fx.base.empty() ? tr("nothing") : fx.base.c_str())) {
        std::string to = fx.base;
        if (ImGui::Selectable(tr("nothing"), fx.base.empty())) to.clear();
        for (const Doc& d : m_docs)
            if (!startsFrom(m_docs, d.name, doc.name) && ImGui::Selectable(d.name.c_str(), d.name == fx.base)) to = d.name;
        ImGui::EndCombo();
        if (to != fx.base) {
            if (to.empty()) fx.base.clear(), doc.base.reset(); // what it had of the other one is its own now
            else {
                Effect own = standalone(fx);
                if (!fx.base.empty() || (own.emitters.size() == 1 && own.emitters[0] == Emitter{})) { // only its own changes move to the new base
                    parse(write(fx, doc.base ? &*doc.base : nullptr), own, nullptr, nullptr, [](const std::string&, std::string&) { return false; });
                    if (fx.base.empty()) own.emitters.clear(); // a new effect as it was made: nothing of its own yet
                }
                const Doc* from = findDoc(m_docs, to);
                own.base = to;
                doc.base = standalone(from->fx);
                fx = rebased(own, std::nullopt, doc.base);
            }
            changed = true;
        }
    }
    std::string tags;
    for (const std::string& t : fx.tags) tags += (tags.empty() ? "" : " ") + t;
    if (const std::string of = doc.name + ":" + tags; m_tagsOf != of) m_tagsOf = of, std::snprintf(m_tags, sizeof(m_tags), "%s", tags.c_str());
    form::label(tr("Tags"), tr("Words to find it by in the list, with spaces between them"));
    ImGui::InputText("##tags", m_tags, sizeof(m_tags));
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        std::vector<std::string> list;
        std::string word;
        for (const char* c = m_tags;; ++c) {
            if (*c && *c != ' ' && *c != ',') {
                word += *c;
                continue;
            }
            if (validName(word) && std::find(list.begin(), list.end(), word) == list.end()) list.push_back(word);
            word.clear();
            if (!*c) break;
        }
        if (list != fx.tags) fx.tags = std::move(list), changed = true;
        m_tagsOf.clear();
    }
    std::string summary;
    const auto add = [&](const std::string& text) { summary += (summary.empty() ? "" : ", ") + text; };
    if (fx.priority) add(trf("priority %d", fx.priority));
    if (fx.cap) add(trf("at most %u", fx.cap));
    if (fx.reachNone > 0.0f) add(trf("up to %g m", static_cast<double>(fx.reachNone)));
    if (!form::foldSection(tr("Limits"), summary.empty() ? tr("none") : summary.c_str())) return changed;
    form::label(tr("Priority"), tr("When there are more particles than the game can hold, effects of a lower priority lose theirs first"));
    changed |= form::slider("##priority", &fx.priority, -5, 5, "%d");
    form::label(tr("Most particles"), tr("Of this effect at once, all of its plays together (0: no limit)"));
    int cap = static_cast<int>(fx.cap);
    if (form::slider("##cap", &cap, 0, 4096, "%d", ImGuiSliderFlags_Logarithmic)) fx.cap = static_cast<uint32_t>(std::max(cap, 0)), changed = true;
    const float half = (form::label(tr("Reach"), tr("From the camera (m): all particles up to the first distance, none from the second one on (0 and 0: everywhere)")) - ImGui::GetStyle().ItemInnerSpacing.x) * 0.5f;
    ImGui::SetNextItemWidth(half);
    changed |= ImGui::DragFloat("##full", &fx.reachFull, 0.2f, 0.0f, 10000.0f, "%.3g", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
    ImGui::SetNextItemWidth(half);
    changed |= ImGui::DragFloat("##noneat", &fx.reachNone, 0.2f, 0.0f, 10000.0f, "%.3g", ImGuiSliderFlags_AlwaysClamp);
    if (changed && fx.reachNone > 0.0f) fx.reachNone = std::max(fx.reachNone, fx.reachFull);
    return changed;
}

void App::pickEmitter(const Effect& fx, int index, bool toggle, bool range) {
    const auto name = [&](int i) -> const std::string& { return fx.emitters[static_cast<size_t>(i)].name; };
    if (range) {
        m_also.clear();
        for (int i = std::min(index, m_emitter); i <= std::max(index, m_emitter); ++i)
            if (i != m_emitter) m_also.insert(name(i));
    } else if (toggle) {
        if (index != m_emitter) {
            if (!m_also.erase(name(index))) m_also.insert(name(index));
        } else if (!m_also.empty()) { // the one in hand goes: another is in hand then
            for (int i = 0; i < static_cast<int>(fx.emitters.size()); ++i)
                if (m_also.erase(name(i))) {
                    m_emitter = i;
                    break;
                }
        }
    } else {
        m_emitter = index;
        m_also.clear();
    }
    m_primary = name(m_emitter);
}

std::vector<size_t> App::selectedEmitters(const Effect& fx) const {
    std::vector<size_t> out;
    for (size_t i = 0; i < fx.emitters.size(); ++i)
        if (static_cast<int>(i) == m_emitter || m_also.count(fx.emitters[i].name)) out.push_back(i);
    return out;
}

bool App::drawEmitters(Doc& doc) {
    Effect& fx = doc.fx;
    bool changed = false;
    std::vector<Emitter>& list = fx.emitters;
    form::section(tr("Emitters"));
    // Edits of the list run after it is drawn
    enum class Do { Nothing, Add, Duplicate, Remove, Up, Down, Reset } what = Do::Nothing;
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
    item(kIconUp, trn("Move up (drawn earlier, behind)"), Do::Up, m_emitter > 0 && m_also.empty());
    item(kIconDown, trn("Move down (drawn later, in front)"), Do::Down, m_emitter + 1 < count && m_also.empty());
    ImGui::NewLine();
    for (int i = 0; i < count; ++i) {
        const Emitter& e = list[static_cast<size_t>(i)];
        ImGui::PushID(i);
        Effect alone; // its picture without the others
        alone.params = fx.params;
        alone.emitters = {e};
        alone.emitters[0].from.clear(); // it would never play
        // With a base: whose emitter it is
        const Emitter* source = nullptr;
        if (doc.base)
            for (const Emitter& b : doc.base->emitters)
                if (b.name == e.name) source = &b;
        const bool own = source && !(*source == e);
        if (mkkit::listRow({.id = "emitter", .name = e.name, .detail = effectDetail(alone),
                            .state = !source ? std::string() : own ? tr("changed") : tr("from the base"),
                            .picture = [&](ImDrawList& draw, ImVec2 min, float size) { effectPicture(draw, min, size, "?e" + std::to_string(i), alone); },
                            .selected = i == m_emitter || m_also.count(e.name) > 0,
                            .tooltip = count > 1 ? tr("Ctrl+click or Shift+click to change several at once") : nullptr}))
            pickEmitter(fx, i, ImGui::GetIO().KeyCtrl, ImGui::GetIO().KeyShift);
        if (ImGui::BeginPopupContextItem("##emitterctx")) {
            if (i != m_emitter && !m_also.count(e.name)) pickEmitter(fx, i, false, false);
            const auto entry = [&](const char* name, Do action, bool enabled) {
                if (ImGui::MenuItem(tr(name), nullptr, false, enabled)) what = action;
            };
            m_shell.commands.menuItem("Copy emitter");
            m_shell.commands.menuItem("Paste emitters");
            entry(trn("Duplicate emitter"), Do::Duplicate, true);
            if (source) entry(trn("Take the base's values"), Do::Reset, own);
            entry(trn("Remove emitter"), Do::Remove, true);
            entry(trn("Move up (drawn earlier, behind)"), Do::Up, i > 0 && m_also.empty());
            entry(trn("Move down (drawn later, in front)"), Do::Down, i + 1 < count && m_also.empty());
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    const size_t at = static_cast<size_t>(m_emitter);
    switch (what) {
    case Do::Nothing: return changed;
    case Do::Duplicate:
        if (!m_also.empty()) { // all that are selected, as pasted after the last of them
            std::vector<size_t> picked = selectedEmitters(fx);
            if (pasteEmitters(fx, copyEmitters(fx, picked), picked.back() + 1) >= 0) m_emitter = static_cast<int>(picked.back()) + 1;
            break;
        }
        [[fallthrough]];
    case Do::Add: {
        Emitter e = what == Do::Duplicate ? list[at] : Emitter{};
        e.name = freeEmitterName(fx, what == Do::Duplicate ? e.name : "emitter");
        list.insert(count ? list.begin() + m_emitter + 1 : list.end(), std::move(e));
        m_emitter = count ? m_emitter + 1 : 0;
        break;
    }
    case Do::Remove: {
        const std::vector<size_t> picked = selectedEmitters(fx);
        for (auto i = picked.rbegin(); i != picked.rend(); ++i) list.erase(list.begin() + static_cast<std::ptrdiff_t>(*i));
        m_emitter = std::max(std::min(m_emitter, static_cast<int>(list.size()) - 1), 0);
        break;
    }
    case Do::Reset:
        for (const Emitter& b : doc.base->emitters)
            if (b.name == list[at].name) list[at] = b;
        break;
    case Do::Up: std::swap(list[at], list[at - 1]), --m_emitter; break;
    case Do::Down: std::swap(list[at], list[at + 1]), ++m_emitter; break;
    }
    m_picked = {};
    m_also.clear();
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

bool App::drawFields(Effect& fx, const Effect* base, const std::string& effect) {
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
        if (validName(name) && freeEmitterName(fx, name) == name) renameEmitter(fx, static_cast<size_t>(m_emitter), name), m_primary = name, changed = true;
        else if (name != e.name) m_notices.warn(tr("An emitter's name has letters, digits, _ and - and is there once."));
        m_naming.clear();
    }
    // Where its values come from, which a changed one can be set back to
    const Emitter defaults;
    const auto sourceOfValues = [&](const std::string& name) -> const Emitter& {
        if (base)
            for (const Emitter& b : base->emitters)
                if (b.name == name) return b;
        return defaults;
    };
    const Emitter* from = &sourceOfValues(e.name);
    // The others that are selected with it take what is changed here
    std::vector<Emitter*> others;
    for (Emitter& other : fx.emitters)
        if (&other != &e && m_also.count(other.name)) others.push_back(&other);
    if (!others.empty()) ImGui::TextWrapped("%s", trf("%d emitters are selected: a setting changed below changes in all of them.", static_cast<int>(others.size()) + 1).c_str());
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##find", tr("Search settings"), m_fieldSearch, sizeof(m_fieldSearch), ImGuiInputTextFlags_EscapeClearsAll);
    const std::string_view search = m_fieldSearch;
    const auto listed = [&](const Field& f) {
        return shown(e, f) && !(std::string_view(f.key) == "facing" && e.draw != Draw::Sprite) &&
               (search.empty() || contains(tr(f.label), search) || contains(f.label, search) || contains(f.key, search));
    };
    const float gutter = 14.0f * form::dpi();
    const char* group = nullptr;
    bool open = false, any = false;
    for (const Field& f : fields()) {
        if (!listed(f)) continue;
        any = true;
        if (!group || std::string_view(group) != f.group) {
            group = f.group;
            // A search shows what it finds, folded or not
            if (!search.empty()) form::section(tr(group)), open = true;
            else {
                int edited = 0;
                for (const Field& other : fields())
                    if (std::string_view(other.group) == group && listed(other) && differs(e, *from, other)) ++edited;
                open = form::foldSection(tr(group), edited ? trf("%d changed", edited).c_str() : "", true);
            }
        }
        if (!open) continue;
        const std::string of = effect + "." + e.name + "." + f.key;
        ImGui::PushID(f.key);
        ImGui::Indent(gutter);
        bool one = false;
        Vec3 was{};
        if (f.kind == Kind::Vec3) was = *static_cast<const Vec3*>(at(e, f));
        if (differs(e, *from, f)) {
            std::string was = formatValue(*from, f);
            if (was.empty()) was = tr("nothing");
            else if (was.size() > 60) was = was.substr(0, 57) + "...";
            if (resetMark(gutter, was)) {
                resetField(e, *from, f), m_picked = {}, changed = true;
                for (Emitter* other : others) resetField(*other, sourceOfValues(other->name), f);
            }
        }
        switch (f.kind) {
        case Kind::UInt:
        case Kind::Float: one = numberRow(e, f, fx, iconFont); break;
        case Kind::Curve: one = curveRows(e, f, of, m_picked, fx, iconFont); break;
        case Kind::Gradient: one = gradientRows(e, f, of, m_picked, fx, iconFont); break;
        case Kind::Vec3:
            form::label(tr(f.label), tr(f.tooltip));
            one = ImGui::DragFloat3("##v", &static_cast<Vec3*>(at(e, f))->x, 0.01f, f.lo, f.hi, "%.2f");
            break;
        case Kind::Text: {
            std::string& v = *static_cast<std::string*>(at(e, f));
            const bool emitter = std::string_view(f.key) == "from", picture = std::string_view(f.key) == "texture", shader = std::string_view(f.key) == "shader";
            const bool model = std::string_view(f.key) == "model" || std::string_view(f.key) == "shapeMesh";
            const float width = form::label(tr(f.label), tr(f.tooltip));
            if (picture || model) {
                const float button = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x;
                ImGui::SetNextItemWidth(std::max(width - (picture ? button * 2.0f : 0.0f), 1.0f));
                mkkit::AssetPicker& picker = picture ? m_textures : m_models;
                picker.project = m_project;
                one = mkkit::assetField("##v", v, picker);
                if (picture) {
                    ImGui::SameLine();
                    if (mkkit::iconButton(kIconImport, tr("Import pictures"), {.iconFont = iconFont})) browsePictures();
                    ImGui::SameLine();
                    one |= pictureLibrary(e);
                }
                break;
            }
            if (ImGui::BeginCombo("##v", !v.empty() ? v.c_str() : emitter ? tr("the effect") : tr("nothing"))) {
                if (ImGui::Selectable(emitter ? tr("the effect") : tr("nothing"), v.empty())) v.clear(), one = true;
                if (emitter) {
                    for (const Emitter& other : fx.emitters)
                        if (other.name != e.name && ImGui::Selectable(other.name.c_str(), v == other.name)) v = other.name, one = true;
                } else {
                    if (ImGui::IsWindowAppearing()) {
                        if (shader) m_assetNames = shaderNames(m_project);
                    }
                    for (const std::string& file : m_assetNames)
                        if (ImGui::Selectable(file.c_str(), v == file)) v = file, one = true;
                }
                ImGui::EndCombo();
            }
            if (emitter && sourceMissing(fx, static_cast<size_t>(m_emitter))) {
                ImGui::PushStyleColor(ImGuiCol_Text, mkkit::warning());
                ImGui::TextWrapped("%s", tr("It never plays: that emitter isn't there, or they go around in a circle."));
                ImGui::PopStyleColor();
            }
            break;
        }
        case Kind::Bursts: one = burstRows(e, f, iconFont); break;
        case Kind::Colliders: one = colliderRows(e, f, iconFont); break;
        case Kind::Graph:
            form::label(tr(f.label), tr(f.tooltip));
            if (ImGui::Button(e.graph.empty() ? tr("Make a graph") : trf("Open (%d nodes)", static_cast<int>(e.graph.nodes.size())).c_str())) showGraph();
            break;
        case Kind::Choice: {
            form::label(tr(f.label), tr(f.tooltip));
            uint32_t& v = *static_cast<uint32_t*>(at(e, f));
            if (ImGui::BeginCombo("##v", choiceLabel(f.choices[std::min<size_t>(v, f.choices.size() - 1)], f.key))) {
                for (uint32_t i = 0; i < f.choices.size(); ++i)
                    if (ImGui::Selectable(choiceLabel(f.choices[i], f.key), i == v)) v = i, one = true;
                ImGui::EndCombo();
            }
            if (const char* why = std::string_view(f.key) == "gpu" ? gpuProblem(fx, static_cast<size_t>(m_emitter)) : nullptr) {
                ImGui::PushStyleColor(ImGuiCol_Text, mkkit::warning());
                ImGui::TextWrapped("%s", trf("The processor moves them: %s", tr(why)).c_str());
                ImGui::PopStyleColor();
            }
            break;
        }
        }
        if (one) {
            changed = true;
            for (Emitter* other : others) carry(e, *other, f, was);
        }
        if (std::any_of(others.begin(), others.end(), [&](const Emitter* other) { return differs(*other, e, f); })) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("%s", tr("Differs among the selected"));
            ImGui::PopStyleColor();
        }
        ImGui::Unindent(gutter);
        ImGui::PopID();
    }
    if (!any) ImGui::TextDisabled("%s", tr("No setting has these words."));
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
        // Several stay selected only while the one in hand is the same
        if (const std::string in = d->fx.emitters.empty() ? std::string() : d->name + "/" + d->fx.emitters[static_cast<size_t>(m_emitter)].name; m_alsoIn != in) {
            if (m_alsoIn.substr(0, m_alsoIn.find('/')) != d->name || (!d->fx.emitters.empty() && d->fx.emitters[static_cast<size_t>(m_emitter)].name != m_primary)) m_also.clear();
            m_alsoIn = in;
        }
        bool changed = drawEffectFields(*d);
        changed |= drawEmitters(*d);
        changed |= drawParams(d->fx);
        if (!d->fx.emitters.empty()) changed |= drawFields(d->fx, d->base ? &*d->base : nullptr, d->name);
        noteEdit(changed, std::move(before));
    }
    ImGui::End();
}

} // namespace mkfx::tool

#include "Values.h"
#include "Doc.h"
#include "Strings.h"

#include <mkkit/ColorPicker.h>
#include <mkkit/Controls.h>
#include <mkkit/Curve.h>
#include <mkkit/Form.h>
#include <mkkit/Gradient.h>
#include <mkkit/Style.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace mkfx::tool {
namespace form = mktool::form;
namespace {

constexpr const char* kIconAdd = "\xEF\x84\x89";    // add
constexpr const char* kIconRemove = "\xEE\xAF\x90"; // subtract
constexpr const char* kIconMore = "\xEE\xA0\xA4"; // more_horizontal
constexpr const char* kEaseLabels[] = {trn("Straight"), trn("Smooth"), trn("Slow start"), trn("Slow end"), trn("Hold")}; // by Ease

ImU32 imColor(Color c) { return IM_COL32(c.r(), c.g(), c.b(), c.a()); }

// A new key at this share of life, in order; its index, or -1 when there is no room between the neighbors
template <class V>
int insertKey(std::vector<Key<V>>& keys, Key<V> key) {
    const int i = mkkit::insertPoint(keys, key);
    if (i > 0) keys[static_cast<size_t>(i)].ease = keys[static_cast<size_t>(i - 1)].ease; // the two halves go on as the segment did
    return i;
}

template <class V>
std::vector<Key<V>>& sideOf(Track<V>& track, int side) { return side == 1 ? track.to : track.keys; }

template <class V>
bool holds(Track<V>& track, const Picked& p) {
    return p.point >= 0 && (p.side == 0 || track.random()) && p.point < static_cast<int>(sideOf(track, p.side).size());
}

template <class V>
bool curved(const Track<V>& track) { return track.keys.size() > 1 || track.to.size() > 1; }

// Under a curve: the picked point's place and how it goes on to the next one
template <class V>
bool pointRows(std::vector<Key<V>>& keys, int point) {
    Key<V>& key = keys[static_cast<size_t>(point)];
    form::label(tr("Point at"));
    float percent = key.at * 100.0f;
    bool changed = ImGui::DragFloat("##at", &percent, 0.5f, 0.0f, 100.0f, "%.1f%%", ImGuiSliderFlags_AlwaysClamp);
    if (changed) mkkit::movePoint(keys, point, percent / 100.0f);
    if (point + 1 < static_cast<int>(keys.size())) {
        form::label(tr("To the next"), tr("How the value goes on to the next point"));
        if (ImGui::BeginCombo("##ease", tr(kEaseLabels[static_cast<size_t>(key.ease)]))) {
            for (int i = 0; i < 5; ++i)
                if (ImGui::Selectable(tr(kEaseLabels[i]), i == static_cast<int>(key.ease))) key.ease = static_cast<Ease>(i), changed = true;
            ImGui::EndCombo();
        }
    }
    return changed;
}

// "..." at the end of a row: over the life or one value, between two, multiplied by a parameter
template <class V>
bool trackItems(Track<V>& track, Picked& picked, const V& second, bool overTime = false) {
    bool changed = false;
    if (ImGui::MenuItem(overTime ? tr("Changes over the duration") : tr("Changes over its life"), nullptr, curved(track))) {
        for (std::vector<Key<V>>* keys : {&track.keys, &track.to}) {
            if (keys->empty()) continue;
            if (curved(track) && keys == &track.keys) { // both sides go flat together
                for (std::vector<Key<V>>* side : {&track.keys, &track.to})
                    if (!side->empty()) *side = {{0.0f, side->front().value, Ease::Linear}};
                break;
            }
            keys->push_back({1.0f, keys->back().value, Ease::Linear});
            break;
        }
        picked.point = -1;
        changed = true;
    }
    if (ImGui::MenuItem(tr("Between two values"), nullptr, track.random())) {
        if (track.random()) track.to.clear();
        else {
            track.to = track.keys;
            for (Key<V>& key : track.to) key.value = second;
        }
        picked = {};
        changed = true;
    }
    ImGui::SetItemTooltip("%s", overTime ? tr("Every round takes its own value between the two") : tr("Every particle takes its own value between the two"));
    return changed;
}

bool paramItems(Emitter& emitter, const Field& field, const Effect& effect) {
    bool changed = false;
    if (!ImGui::BeginMenu(tr("Multiplied by"))) return false;
    const std::string* now = boundParam(emitter, field.key);
    const std::string name = now ? *now : std::string();
    if (ImGui::MenuItem(tr("Nothing"), nullptr, name.empty())) bindParam(emitter, field.key, {}), changed = true;
    bool any = false;
    for (const Param& p : effect.params) {
        if (!bindable(field, p.isColor)) continue;
        any = true;
        if (ImGui::MenuItem(p.name.c_str(), nullptr, name == p.name)) bindParam(emitter, field.key, p.name), changed = true;
    }
    if (!any) ImGui::TextDisabled("%s", tr("Add a parameter first (Parameters)"));
    ImGui::EndMenu();
    return changed;
}

float moreWidth() { return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x; }

template <class Items>
bool moreButton(bool iconFont, Items&& items) {
    bool changed = false;
    ImGui::SameLine();
    if (mkkit::iconButton(kIconMore, tr("More for this value"), {.iconFont = iconFont})) ImGui::OpenPopup("##more");
    if (ImGui::BeginPopup("##more")) {
        changed = items();
        ImGui::EndPopup();
    }
    return changed;
}

void boundNote(const Emitter& emitter, const Field& field) {
    if (const std::string* param = boundParam(emitter, field.key)) form::labelText("", trf("times %s", param->c_str()).c_str());
}

// What the kit's editors report (mkkit/KeyPoints.h), done to the keys of one side. False: nothing changed
template <class V>
bool applyEdit(const mkkit::PointEdit& edit, std::vector<Key<V>>& keys, const Key<V>& fresh, mkkit::PointPick& pick) {
    using Action = mkkit::PointEdit::Action;
    if (edit.action == Action::Add) {
        const int added = insertKey(keys, fresh);
        if (added >= 0) pick = {edit.line, added};
        return added >= 0;
    }
    if (edit.action == Action::Remove) {
        keys.erase(keys.begin() + edit.point);
        if (keys.size() == 1) keys[0].at = 0.0f; // one value: no place
        return true;
    }
    if (edit.action != Action::Move) return false;
    if (keys.size() > 1) mkkit::movePoint(keys, edit.point, edit.at);
    return true;
}

// Curves to start from, over the life: the share of the peak at each point
struct Shape {
    const char* name;
    std::vector<CurveKey> keys;
};
const std::vector<Shape>& shapes() {
    static const std::vector<Shape> list = {
        {trn("Fade out"), {{0.0f, 1.0f, Ease::Linear}, {1.0f, 0.0f, Ease::Linear}}},
        {trn("Fade in"), {{0.0f, 0.0f, Ease::Linear}, {1.0f, 1.0f, Ease::Linear}}},
        {trn("In and out"), {{0.0f, 0.0f, Ease::Smooth}, {0.5f, 1.0f, Ease::Smooth}, {1.0f, 0.0f, Ease::Linear}}},
        {trn("Quick in, slow out"), {{0.0f, 0.0f, Ease::Out}, {0.15f, 1.0f, Ease::Smooth}, {1.0f, 0.0f, Ease::Linear}}},
        {trn("Hold, then out"), {{0.0f, 1.0f, Ease::Linear}, {0.7f, 1.0f, Ease::Smooth}, {1.0f, 0.0f, Ease::Linear}}},
    };
    return list;
}

// The shape with each side's own peak (the value farthest from 0), so the curve keeps its size
bool shapeMenu(Curve& c, const Field& field) {
    if (ImGui::Button(tr("Curve shape"))) ImGui::OpenPopup("##shape");
    ImGui::SetItemTooltip("%s", tr("Start from a common curve, as high as this one is"));
    bool changed = false;
    if (ImGui::BeginPopup("##shape")) {
        for (const Shape& shape : shapes()) {
            if (!ImGui::MenuItem(tr(shape.name))) continue;
            for (std::vector<CurveKey>* keys : {&c.keys, &c.to}) {
                if (keys->empty()) continue;
                float peak = 0.0f;
                for (const CurveKey& key : *keys)
                    if (std::fabs(key.value) > std::fabs(peak)) peak = key.value;
                if (peak == 0.0f) peak = field.hi * 0.25f;
                *keys = shape.keys;
                for (CurveKey& key : *keys) key.value *= peak;
            }
            changed = true;
        }
        ImGui::EndPopup();
    }
    return changed;
}

// The rate's curve runs over the emitter's duration, every other one over a particle's life
bool overDuration(const Field& field) { return std::string_view(field.key) == "rateOverTime"; }

// The curve with the values it spans on the left, the share of life below, and buttons for a shape and a larger graph
bool curveGraph(Curve& c, const Field& field, Picked& picked) {
    std::vector<mkkit::CurvePoint> points[2];
    std::vector<mkkit::CurveLine> lines;
    for (int side = 0; side < (c.random() ? 2 : 1); ++side) {
        const std::vector<CurveKey>& keys = sideOf(c, side);
        for (const CurveKey& key : keys) points[side].push_back({key.at, key.value});
        lines.push_back({points[side], [&keys](float at) { return sample(keys, at); }});
    }
    mkkit::PointPick pick{picked.side, picked.point};
    ImGuiStorage& store = *ImGui::GetStateStorage();
    const ImGuiID largeId = ImGui::GetID("##large");
    const bool large = store.GetBool(largeId);
    const auto number = [](float v) {
        char text[32];
        std::snprintf(text, sizeof(text), "%.3g", static_cast<double>(v));
        return std::string(text);
    };
    const float dpi = form::dpi(), small = ImGui::GetStyle().FontSizeBase * 0.85f;
    const mkkit::CurveRange about = mkkit::curveRange(lines);
    ImGui::PushFont(nullptr, small);
    const float left = std::max(ImGui::CalcTextSize(number(about.hi).c_str()).x, ImGui::CalcTextSize(number(about.lo).c_str()).x) + 4.0f * dpi;
    ImGui::PopFont();
    ImGui::Indent(left);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = large ? 240.0f : 96.0f;
    const bool time = overDuration(field);
    const mkkit::PointEdit edit = mkkit::curveEditor("##curve", lines, pick, {.height = height, .positive = field.lo >= 0.0f, .text = [time](const mkkit::CurvePoint& p) {
        return trf(time ? "%.0f%% of the duration: %.3g" : "%.0f%% of life: %.3g", static_cast<double>(p.at * 100.0f), static_cast<double>(p.value));
    }});
    // The range the editor drew with (it holds still during a drag)
    const float lo = store.GetFloat(ImGui::GetID("##curvelo"), about.lo), hi = store.GetFloat(ImGui::GetID("##curvehi"), about.hi);
    ImGui::PushFont(nullptr, small);
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    const ImU32 dim = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    const float pad = 8.0f * dpi, inside = height * dpi - 2.0f * pad, line = ImGui::GetTextLineHeight();
    for (const float share : {0.0f, 0.5f, 1.0f}) {
        const std::string text = number(lo + (hi - lo) * share);
        if (share == 0.5f && !large) continue;
        draw.AddText(ImVec2(a.x - ImGui::CalcTextSize(text.c_str()).x - 3.0f * dpi, a.y + pad + inside * (1.0f - share) - line * 0.5f), dim, text.c_str());
    }
    const float y = ImGui::GetCursorScreenPos().y - ImGui::GetStyle().ItemSpacing.y * 0.5f;
    const std::string middle = time ? tr("50% of the duration") : tr("50% of life");
    draw.AddText(ImVec2(a.x + pad, y), dim, "0%");
    draw.AddText(ImVec2(a.x + (width - ImGui::CalcTextSize(middle.c_str()).x) * 0.5f, y), dim, middle.c_str());
    draw.AddText(ImVec2(a.x + width - pad - ImGui::CalcTextSize("100%").x, y), dim, "100%");
    ImGui::Dummy(ImVec2(width, line));
    ImGui::PopFont();
    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg)); // framed, like the fields around
    bool changed = shapeMenu(c, field);
    ImGui::SameLine();
    if (ImGui::Button(large ? tr("Smaller") : tr("Larger"))) store.SetBool(largeId, !large);
    ImGui::PopStyleColor();
    ImGui::Unindent(left);
    if (changed) {
        picked.point = -1;
        return true; // the points the editor knew are gone
    }
    if (edit) {
        std::vector<CurveKey>& keys = sideOf(c, edit.line);
        changed = applyEdit(edit, keys, CurveKey{edit.at, edit.value, Ease::Linear}, pick);
        if (edit.action == mkkit::PointEdit::Action::Move) keys[static_cast<size_t>(edit.point)].value = edit.value;
    }
    picked.side = pick.line, picked.point = pick.point;
    return changed;
}

bool ramp(std::vector<ColorKey>& keys, int side, Picked& picked) {
    std::vector<mkkit::GradientStop> stops;
    for (const ColorKey& key : keys) stops.push_back({key.at, imColor(key.value)});
    mkkit::PointPick pick{picked.side, picked.point};
    const mkkit::PointEdit edit = mkkit::gradientBar(side ? "##ramp1" : "##ramp0", stops, [&keys](float at) { return imColor(sample(keys, at)); }, pick,
                                                     {.line = side, .text = [](float at) { return trf("%.0f%% of life", static_cast<double>(at * 100.0f)); }});
    const bool changed = edit && applyEdit(edit, keys, ColorKey{edit.at, sample(keys, edit.at), Ease::Linear}, pick);
    picked.side = pick.line, picked.point = pick.point;
    return changed;
}

} // namespace

bool numberRow(Emitter& emitter, const Field& field, const Effect& effect, bool iconFont) {
    void* p = at(emitter, field);
    const float width = form::label(tr(field.label), tr(field.tooltip));
    ImGui::SetNextItemWidth(std::max(width - moreWidth(), 1.0f));
    bool changed = false;
    if (field.kind == Kind::UInt) {
        int v = static_cast<int>(*static_cast<uint32_t*>(p));
        changed = form::slider("##v", &v, static_cast<int>(field.lo), static_cast<int>(field.hi), "%d", field.logarithmic ? ImGuiSliderFlags_Logarithmic : 0);
        if (changed) *static_cast<uint32_t*>(p) = static_cast<uint32_t>(std::max(v, 0));
    } else changed = form::slider("##v", static_cast<float*>(p), field.lo, field.hi, "%.3g", field.logarithmic ? ImGuiSliderFlags_Logarithmic : 0);
    changed |= moreButton(iconFont, [&] { return paramItems(emitter, field, effect); });
    boundNote(emitter, field);
    return changed;
}

bool curveRows(Emitter& emitter, const Field& field, const std::string& of, Picked& picked, const Effect& effect, bool iconFont) {
    Curve& c = *static_cast<Curve*>(at(emitter, field));
    if (c.keys.empty()) c.keys = {{0.0f, 0.0f, Ease::Linear}};
    Picked none, &mine = picked.of == of ? picked : none;
    const float width = form::label(tr(field.label), tr(field.tooltip));
    const auto items = [&] {
        const float first = c.keys.front().value;
        bool changed = trackItems(c, mine, first != 0.0f ? first * 1.5f : field.hi * 0.25f, overDuration(field));
        changed |= paramItems(emitter, field, effect);
        return changed;
    };
    bool changed = false;
    if (!curved(c)) {
        const float room = std::max(width - moreWidth(), 1.0f), gap = ImGui::GetStyle().ItemInnerSpacing.x;
        ImGui::SetNextItemWidth(c.random() ? (room - gap) * 0.5f : room);
        changed |= form::slider("##v", &c.keys[0].value, field.lo, field.hi, "%.3g");
        if (c.random()) {
            ImGui::SameLine(0.0f, gap);
            ImGui::SetNextItemWidth((room - gap) * 0.5f);
            changed |= form::slider("##to", &c.to[0].value, field.lo, field.hi, "%.3g");
        }
        changed |= moreButton(iconFont, items);
    } else {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", c.random() ? tr("Between two curves") : overDuration(field) ? tr("Over the duration") : tr("Over its life"));
        ImGui::SameLine(0.0f, 0.0f);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - moreWidth() - ImGui::GetStyle().ItemSpacing.x));
        ImGui::Dummy(ImVec2(0.0f, ImGui::GetFrameHeight()));
        changed |= moreButton(iconFont, items);
        const int side = mine.side, point = mine.point;
        changed |= curveGraph(c, field, mine);
        if (&mine == &none && (none.point != point || none.side != side)) picked = {of, none.side, none.point}; // a point of this curve was picked
        if (picked.of == of && holds(c, picked)) {
            std::vector<CurveKey>& keys = sideOf(c, picked.side);
            changed |= pointRows(keys, picked.point);
            form::label(tr("Value"));
            changed |= ImGui::DragFloat("##value", &keys[static_cast<size_t>(picked.point)].value, std::max((field.hi - field.lo) * 0.002f, 0.001f), field.lo >= 0.0f ? 0.0f : -1000.0f, 1000.0f,
                                        "%.3g", ImGuiSliderFlags_AlwaysClamp);
        }
    }
    boundNote(emitter, field);
    return changed;
}

bool gradientRows(Emitter& emitter, const Field& field, const std::string& of, Picked& picked, const Effect& effect, bool iconFont) {
    Gradient& g = *static_cast<Gradient*>(at(emitter, field));
    if (g.keys.empty()) g.keys = {{0.0f, Color{}, Ease::Linear}};
    Picked none, &mine = picked.of == of ? picked : none;
    const float width = form::label(tr(field.label), tr(field.tooltip));
    const auto items = [&] {
        bool changed = trackItems(g, mine, g.keys.back().value);
        changed |= paramItems(emitter, field, effect);
        return changed;
    };
    bool changed = false;
    if (!curved(g)) {
        const float room = std::max(width - moreWidth(), 1.0f), gap = ImGui::GetStyle().ItemInnerSpacing.x;
        ImGui::SetNextItemWidth(g.random() ? (room - gap) * 0.5f : room);
        changed |= colorField("##v", g.keys[0].value);
        if (g.random()) {
            ImGui::SameLine(0.0f, gap);
            ImGui::SetNextItemWidth((room - gap) * 0.5f);
            changed |= colorField("##to", g.to[0].value);
        }
        changed |= moreButton(iconFont, items);
    } else {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", g.random() ? tr("Between two curves") : tr("Over its life"));
        ImGui::SameLine(0.0f, 0.0f);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - moreWidth() - ImGui::GetStyle().ItemSpacing.x));
        ImGui::Dummy(ImVec2(0.0f, ImGui::GetFrameHeight()));
        changed |= moreButton(iconFont, items);
        const int side = mine.side, point = mine.point;
        changed |= ramp(g.keys, 0, mine);
        if (g.random()) changed |= ramp(g.to, 1, mine);
        if (&mine == &none && (none.point != point || none.side != side)) picked = {of, none.side, none.point};
        if (picked.of == of && holds(g, picked)) {
            std::vector<ColorKey>& keys = sideOf(g, picked.side);
            changed |= pointRows(keys, picked.point);
            form::label(tr("Color"));
            changed |= colorField("##color", keys[static_cast<size_t>(picked.point)].value);
        }
    }
    boundNote(emitter, field);
    return changed;
}

bool freeCurve(Curve& curve, const std::string& of, Picked& picked) {
    static const Field* const size = findField("size");
    Field field = *size;
    field.key = "graph", field.lo = -10.0f, field.hi = 10.0f;
    Picked none, &mine = picked.of == of ? picked : none;
    const int side = mine.side, point = mine.point;
    bool changed = curveGraph(curve, field, mine);
    if (&mine == &none && (none.point != point || none.side != side)) picked = {of, none.side, none.point};
    if (picked.of != of || !holds(curve, picked)) return changed;
    changed |= pointRows(curve.keys, picked.point);
    form::label(tr("Value"));
    return ImGui::DragFloat("##value", &curve.keys[static_cast<size_t>(picked.point)].value, 0.02f, 0.0f, 0.0f, "%.3g") || changed;
}

bool freeGradient(Gradient& gradient, const std::string& of, Picked& picked) {
    Picked none, &mine = picked.of == of ? picked : none;
    const int side = mine.side, point = mine.point;
    bool changed = ramp(gradient.keys, 0, mine);
    if (&mine == &none && (none.point != point || none.side != side)) picked = {of, none.side, none.point};
    if (picked.of != of || !holds(gradient, picked)) return changed;
    changed |= pointRows(gradient.keys, picked.point);
    form::label(tr("Color"));
    return colorField("##color", gradient.keys[static_cast<size_t>(picked.point)].value) || changed;
}

bool burstRows(Emitter& emitter, const Field& field, bool iconFont) {
    std::vector<Burst>& list = *static_cast<std::vector<Burst>*>(at(emitter, field));
    bool changed = false;
    int remove = -1;
    form::label(tr(field.label), tr(field.tooltip));
    if (mkkit::iconButton(kIconAdd, tr("Add burst"), {.iconFont = iconFont})) {
        addBurst(emitter, 10u);
        changed = true;
    }
    for (int i = 0; i < static_cast<int>(list.size()); ++i) {
        Burst& b = list[static_cast<size_t>(i)];
        ImGui::PushID(i);
        const float width = form::label("", tr("When (s) and how many")), gap = ImGui::GetStyle().ItemInnerSpacing.x, half = std::max((width - moreWidth() - gap) * 0.5f, 1.0f);
        ImGui::SetNextItemWidth(half);
        // Between its neighbors, so that the rows stay in order while it is dragged
        const auto [lo, hi] = burstRoom(emitter, static_cast<size_t>(i));
        float to = b.at;
        if (ImGui::DragFloat("##at", &to, 0.01f, lo, std::max(hi, lo + 0.001f), "%.2f s", ImGuiSliderFlags_AlwaysClamp)) changed |= moveBurst(emitter, static_cast<size_t>(i), to);
        ImGui::SameLine(0.0f, gap);
        ImGui::SetNextItemWidth(half);
        int count = static_cast<int>(b.count);
        if (ImGui::DragInt("##count", &count, 0.5f, 0, static_cast<int>(kMaxCount), "%d", ImGuiSliderFlags_AlwaysClamp)) b.count = static_cast<uint32_t>(count), changed = true;
        ImGui::SameLine();
        if (mkkit::iconButton(kIconRemove, tr("Remove burst"), {.iconFont = iconFont})) remove = i;
        // Again (0: once), how often with that (0: to the end) and the chance
        const float third = std::max((width - moreWidth() - gap * 2.0f) / 3.0f, 1.0f);
        form::label("", tr("Again every (s), how often in all, and the chance"));
        ImGui::SetNextItemWidth(third);
        float every = b.every;
        if (ImGui::DragFloat("##every", &every, 0.01f, 0.0f, 60.0f, every > 0.0f ? tr("every %.2f s") : tr("once"), ImGuiSliderFlags_AlwaysClamp))
            b.every = every > 0.0f ? std::max(every, kMinBurstEvery) : 0.0f, changed = true;
        ImGui::SameLine(0.0f, gap);
        ImGui::SetNextItemWidth(third);
        ImGui::BeginDisabled(b.every <= 0.0f);
        int times = static_cast<int>(b.times);
        if (ImGui::DragInt("##times", &times, 0.2f, 0, 1000, times ? "x%d" : tr("to the end"), ImGuiSliderFlags_AlwaysClamp)) b.times = static_cast<uint32_t>(times), changed = true;
        ImGui::EndDisabled();
        ImGui::SameLine(0.0f, gap);
        ImGui::SetNextItemWidth(third);
        changed |= ImGui::DragFloat("##chance", &b.chance, 0.5f, 0.0f, 100.0f, "%.0f%%", ImGuiSliderFlags_AlwaysClamp);
        ImGui::PopID();
    }
    if (remove >= 0) list.erase(list.begin() + remove), changed = true;
    return changed;
}

bool colliderRows(Emitter& emitter, const Field& field, bool iconFont) {
    std::vector<Collider>& list = *static_cast<std::vector<Collider>*>(at(emitter, field));
    static constexpr const char* kNames[] = {trn("Plane"), trn("Sphere"), trn("Box")}; // by Collider::Shape
    bool changed = false;
    int remove = -1;
    form::label(tr(field.label), tr(field.tooltip));
    if (mkkit::iconButton(kIconAdd, tr("Add collider"), {.iconFont = iconFont})) ImGui::OpenPopup("##addcollider");
    if (ImGui::BeginPopup("##addcollider")) {
        for (int shape = 0; shape < 3; ++shape) {
            if (!ImGui::MenuItem(tr(kNames[shape]))) continue;
            Collider c;
            c.shape = static_cast<Collider::Shape>(shape);
            if (c.shape == Collider::Shape::Plane) c.at = {0.0f, -0.5f, 0.0f};
            else if (c.shape == Collider::Shape::Sphere) c.at = {0.0f, 1.0f, 0.0f}, c.size = {0.5f, 0.0f, 0.0f};
            else c.at = {0.0f, 1.0f, 0.0f}, c.size = {1.0f, 0.25f, 1.0f};
            list.push_back(c);
            changed = true;
        }
        ImGui::EndPopup();
    }
    for (int i = 0; i < static_cast<int>(list.size()); ++i) {
        Collider& c = list[static_cast<size_t>(i)];
        ImGui::PushID(i);
        const float width = form::label(tr(kNames[static_cast<size_t>(c.shape)]), c.shape == Collider::Shape::Plane ? tr("A point of it, from the effect's place (m)") : tr("Its middle, from the effect's place (m)"));
        ImGui::SetNextItemWidth(std::max(width - moreWidth(), 1.0f));
        changed |= ImGui::DragFloat3("##at", &c.at.x, 0.01f, 0.0f, 0.0f, "%.2f");
        ImGui::SameLine();
        if (mkkit::iconButton(kIconRemove, tr("Remove collider"), {.iconFont = iconFont})) remove = i;
        if (c.shape == Collider::Shape::Plane) {
            form::label("", tr("Toward the side particles stay on"));
            Vec3 n = c.size;
            if (ImGui::DragFloat3("##size", &n.x, 0.01f, -1.0f, 1.0f, "%.2f") && (n.x != 0.0f || n.y != 0.0f || n.z != 0.0f)) c.size = n, changed = true;
        } else if (c.shape == Collider::Shape::Sphere) {
            form::label("", tr("Radius (m)"));
            changed |= ImGui::DragFloat("##size", &c.size.x, 0.01f, 0.0f, 1000.0f, "%.2f m", ImGuiSliderFlags_AlwaysClamp);
        } else {
            form::label("", tr("Its sides (m)"));
            changed |= ImGui::DragFloat3("##size", &c.size.x, 0.01f, 0.0f, 1000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        }
        form::label("", tr("A particle that touches it is gone, instead of bouncing"));
        changed |= ImGui::Checkbox(tr("Kills"), &c.kill);
        ImGui::PopID();
    }
    if (remove >= 0) list.erase(list.begin() + remove), changed = true;
    return changed;
}

bool colorField(const char* id, Color& c) {
    float v[4] = {c.r() / 255.0f, c.g() / 255.0f, c.b() / 255.0f, c.a() / 255.0f};
    if (!mktool::color::edit(id, v, ImGuiColorEditFlags_AlphaBar, false, tr("Outside sRGB: chroma lowered to fit"))) return false;
    const auto byte = [](float x) { return static_cast<uint8_t>(std::clamp(x, 0.0f, 1.0f) * 255.0f + 0.5f); };
    c = Color::rgb(byte(v[0]), byte(v[1]), byte(v[2]), byte(v[3]));
    return true;
}

} // namespace mkfx::tool

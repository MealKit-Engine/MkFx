#include "Values.h"
#include "Strings.h"

#include <mkkit/ColorPicker.h>
#include <mkkit/Controls.h>
#include <mkkit/Form.h>
#include <mkkit/Style.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace mkfx::tool {
namespace form = mktool::form;
namespace {

constexpr const char* kIconAdd = "\xEF\x84\x89";    // add
constexpr const char* kIconRemove = "\xEE\xAF\x90"; // subtract
constexpr const char* kIconMore = "\xEE\xA0\xA4"; // more_horizontal
constexpr float kGap = 0.01f; // least distance between two points, as a share of life
constexpr const char* kEaseLabels[] = {trn("Straight"), trn("Smooth"), trn("Slow start"), trn("Slow end"), trn("Hold")}; // by Ease

ImU32 imColor(Color c) { return IM_COL32(c.r(), c.g(), c.b(), c.a()); }
float rounded(float v) { return std::round(v * 1000.0f) / 1000.0f; } // short numbers in the file

// A new key at this share of life, in order; its index, or -1 when there is no room between the neighbors
template <class V>
int insertKey(std::vector<Key<V>>& keys, Key<V> key) {
    key.at = rounded(key.at);
    size_t i = 0;
    while (i < keys.size() && keys[i].at < key.at) ++i;
    if ((i && key.at - keys[i - 1].at < kGap) || (i < keys.size() && keys[i].at - key.at < kGap)) return -1;
    if (i) key.ease = keys[i - 1].ease; // the two halves go on as the segment did
    keys.insert(keys.begin() + static_cast<std::ptrdiff_t>(i), key);
    return static_cast<int>(i);
}

template <class V>
void moveKey(std::vector<Key<V>>& keys, int point, float at) {
    const size_t i = static_cast<size_t>(point);
    const float lo = i ? keys[i - 1].at + kGap : 0.0f, hi = i + 1 < keys.size() ? keys[i + 1].at - kGap : 1.0f;
    if (lo <= hi) keys[i].at = std::clamp(rounded(at), lo, hi);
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
    if (changed) moveKey(keys, point, percent / 100.0f);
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
bool trackItems(Track<V>& track, Picked& picked, const V& second) {
    bool changed = false;
    if (ImGui::MenuItem(tr("Changes over its life"), nullptr, curved(track))) {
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
    ImGui::SetItemTooltip("%s", tr("Every particle takes its own value between the two"));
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

struct Scale { // of a curve's graph
    float lo = 0.0f, hi = 1.0f;
};

Scale scaleOf(const Curve& c) {
    Scale s{0.0f, 0.0f};
    for (const std::vector<CurveKey>* keys : {&c.keys, &c.to})
        for (const CurveKey& key : *keys) s.lo = std::min(s.lo, key.value), s.hi = std::max(s.hi, key.value);
    const float room = std::max((s.hi - s.lo) * 0.25f, 0.01f);
    return {s.lo < 0.0f ? s.lo - room : 0.0f, s.hi + room};
}

bool curveGraph(Curve& c, const Field& field, Picked& picked) {
    const float dpi = form::dpi(), pad = 8.0f * dpi, reach = 9.0f * dpi;
    const ImVec2 a = ImGui::GetCursorScreenPos(), size(std::max(ImGui::GetContentRegionAvail().x, 4.0f * pad), 96.0f * dpi);
    ImGui::InvisibleButton("##curve", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    ImGui::SetItemTooltip("%s", tr("Double-click to add a point, drag to move it, right-click to remove it.")); // on a point, its value (below)
    const bool hovered = ImGui::IsItemHovered(), held = ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left);
    // The scale holds still while a point is dragged; a drag past the edge makes room when it is let go
    static Scale held_;
    if (!held || ImGui::IsItemActivated()) held_ = scaleOf(c);
    const Scale s = held ? held_ : scaleOf(c);
    const float w = size.x - 2.0f * pad, h = size.y - 2.0f * pad;
    const auto place = [&](float at, float value) { return ImVec2(a.x + pad + w * at, a.y + pad + h * (1.0f - (value - s.lo) / (s.hi - s.lo))); };
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const float at = std::clamp((mouse.x - a.x - pad) / w, 0.0f, 1.0f);
    float value = s.lo + (1.0f - (mouse.y - a.y - pad) / h) * (s.hi - s.lo);
    value = std::round(value * 1000.0f) / 1000.0f;
    if (field.lo >= 0.0f) value = std::max(value, 0.0f);

    Picked over;
    if (hovered && (!held || ImGui::IsItemActivated())) {
        float nearest = reach;
        for (int side = 0; side < (c.random() ? 2 : 1); ++side)
            for (int i = 0; i < static_cast<int>(sideOf(c, side).size()); ++i) {
                const CurveKey& key = sideOf(c, side)[static_cast<size_t>(i)];
                const ImVec2 p = place(key.at, key.value);
                const float d = std::hypot(p.x - mouse.x, p.y - mouse.y);
                if (d < nearest) nearest = d, over.side = side, over.point = i;
            }
    }
    bool changed = false;
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        picked.point = over.point;
        if (over.point >= 0) picked.side = over.side;
    }
    if (hovered && over.point < 0 && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        // On the curve that is closer to the mouse
        const int side = c.random() && std::fabs(sample(c.to, at) - value) < std::fabs(sample(c.keys, at) - value) ? 1 : 0;
        if (const int added = insertKey(sideOf(c, side), CurveKey{at, value, Ease::Linear}); added >= 0) picked.side = side, picked.point = added, changed = true;
    } else if (over.point >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && sideOf(c, over.side).size() > 1) {
        std::vector<CurveKey>& keys = sideOf(c, over.side);
        keys.erase(keys.begin() + over.point);
        if (keys.size() == 1) keys[0].at = 0.0f; // one value: no place
        picked.point = -1, over.point = -1, changed = true;
    } else if (held && holds(c, picked) && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
        std::vector<CurveKey>& keys = sideOf(c, picked.side);
        if (keys.size() > 1) moveKey(keys, picked.point, at);
        keys[static_cast<size_t>(picked.point)].value = value;
        changed = true;
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 b(a.x + size.x, a.y + size.y);
    draw->AddRectFilled(a, b, ImGui::GetColorU32(ImGuiCol_FrameBg), 4.0f * dpi);
    draw->PushClipRect(a, b, true);
    const ImU32 gridColor = ImGui::GetColorU32(mkkit::gray(6));
    for (int i = 0; i <= 4; ++i) {
        const float x = a.x + pad + w * static_cast<float>(i) / 4.0f;
        draw->AddLine(ImVec2(x, a.y + pad), ImVec2(x, a.y + pad + h), gridColor);
    }
    draw->AddLine(place(0.0f, 0.0f), place(1.0f, 0.0f), gridColor);
    const ImU32 lineColor = ImGui::GetColorU32(form::accent());
    const int steps = std::clamp(static_cast<int>(w / (3.0f * dpi)), 16, 256);
    if (c.random()) { // what the particles can take; without soft edges, which would show between the strips
        const ImDrawListFlags flags = draw->Flags;
        draw->Flags &= ~ImDrawListFlags_AntiAliasedFill;
        for (int i = 0; i < steps; ++i) {
            const float t0 = static_cast<float>(i) / static_cast<float>(steps), t1 = static_cast<float>(i + 1) / static_cast<float>(steps);
            draw->AddQuadFilled(place(t0, sample(c.keys, t0)), place(t1, sample(c.keys, t1)), place(t1, sample(c.to, t1)), place(t0, sample(c.to, t0)), ImGui::GetColorU32(form::accent(0.18f)));
        }
        draw->Flags = flags;
    }
    for (int side = 0; side < (c.random() ? 2 : 1); ++side) {
        const std::vector<CurveKey>& keys = sideOf(c, side);
        for (int i = 0; i < steps; ++i) {
            const float t0 = static_cast<float>(i) / static_cast<float>(steps), t1 = static_cast<float>(i + 1) / static_cast<float>(steps);
            draw->AddLine(place(t0, sample(keys, t0)), place(t1, sample(keys, t1)), lineColor, 2.0f * dpi);
        }
        for (int i = 0; i < static_cast<int>(keys.size()); ++i) {
            const ImVec2 p = place(keys[static_cast<size_t>(i)].at, keys[static_cast<size_t>(i)].value);
            const bool isOver = over.point == i && over.side == side, isPicked = picked.point == i && picked.side == side;
            draw->AddCircleFilled(p, (isOver ? 6.0f : 4.5f) * dpi, isPicked ? lineColor : ImGui::GetColorU32(ImGuiCol_FrameBg));
            draw->AddCircle(p, (isOver ? 6.0f : 4.5f) * dpi, isPicked ? ImGui::GetColorU32(ImGuiCol_Text) : lineColor, 0, 1.5f * dpi);
        }
    }
    draw->PopClipRect();
    const Picked& shown = over.point >= 0 ? over : picked;
    if ((over.point >= 0 || held) && holds(c, shown)) {
        const CurveKey& key = sideOf(c, shown.side)[static_cast<size_t>(shown.point)];
        ImGui::SetTooltip("%s", trf("%.0f%% of life: %.3g", static_cast<double>(key.at * 100.0f), static_cast<double>(key.value)).c_str());
    }
    return changed;
}

bool ramp(std::vector<ColorKey>& keys, int side, Picked& picked) {
    const float dpi = form::dpi(), pad = 8.0f * dpi, bar = 24.0f * dpi, handle = 6.0f * dpi;
    const ImVec2 a = ImGui::GetCursorScreenPos(), size(std::max(ImGui::GetContentRegionAvail().x, 4.0f * pad), bar + handle * 2.0f + 4.0f * dpi);
    ImGui::PushID(side);
    ImGui::InvisibleButton("##ramp", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    ImGui::SetItemTooltip("%s", tr("Double-click to add a point, drag to move it, right-click to remove it."));
    const bool hovered = ImGui::IsItemHovered(), held = ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left);
    const float w = size.x - 2.0f * pad, x0 = a.x + pad;
    const float mouse = ImGui::GetIO().MousePos.x, at = std::clamp((mouse - x0) / w, 0.0f, 1.0f);
    int over = -1;
    if (hovered)
        for (int i = 0; i < static_cast<int>(keys.size()); ++i)
            if (std::fabs(x0 + w * keys[static_cast<size_t>(i)].at - mouse) < 9.0f * dpi) over = i;
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) picked.point = over, picked.side = side;
    bool changed = false;
    if (hovered && over < 0 && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        if (const int added = insertKey(keys, ColorKey{at, sample(keys, at), Ease::Linear}); added >= 0) picked.point = added, changed = true;
    } else if (over >= 0 && keys.size() > 1 && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        keys.erase(keys.begin() + over);
        if (keys.size() == 1) keys[0].at = 0.0f;
        picked.point = over = -1, changed = true;
    } else if (held && picked.side == side && picked.point >= 0 && picked.point < static_cast<int>(keys.size()) && keys.size() > 1 && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
        moveKey(keys, picked.point, at);
        changed = true;
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float cell = bar * 0.5f; // a checkerboard behind it shows the alpha
    for (int i = 0; static_cast<float>(i) * cell < w; ++i)
        for (int j = 0; j < 2; ++j)
            draw->AddRectFilled(ImVec2(x0 + static_cast<float>(i) * cell, a.y + static_cast<float>(j) * cell),
                                ImVec2(std::min(x0 + static_cast<float>(i + 1) * cell, x0 + w), a.y + static_cast<float>(j + 1) * cell),
                                ((i + j) & 1) ? IM_COL32(110, 110, 110, 255) : IM_COL32(70, 70, 70, 255));
    const int steps = std::clamp(static_cast<int>(w / (4.0f * dpi)), 16, 200);
    for (int i = 0; i < steps; ++i) {
        const float t0 = static_cast<float>(i) / static_cast<float>(steps), t1 = static_cast<float>(i + 1) / static_cast<float>(steps);
        const ImU32 c0 = imColor(sample(keys, t0)), c1 = imColor(sample(keys, t1));
        draw->AddRectFilledMultiColor(ImVec2(x0 + w * t0, a.y), ImVec2(x0 + w * t1, a.y + bar), c0, c1, c1, c0);
    }
    for (int i = 0; i < static_cast<int>(keys.size()); ++i) {
        const ColorKey& k = keys[static_cast<size_t>(i)];
        const bool isPicked = picked.side == side && picked.point == i;
        const ImVec2 c(x0 + w * k.at, a.y + bar + 3.0f * dpi + handle), lo(c.x - handle, c.y - handle), hi(c.x + handle, c.y + handle);
        draw->AddRectFilled(lo, hi, imColor(Color::rgb(k.value.r(), k.value.g(), k.value.b())), 3.0f * dpi);
        draw->AddRect(lo, hi, ImGui::GetColorU32(isPicked ? form::accent() : i == over ? mkkit::gray(12) : mkkit::gray(9)), 3.0f * dpi, 0, (isPicked ? 2.0f : 1.0f) * dpi);
    }
    if (over >= 0) ImGui::SetTooltip("%s", trf("%.0f%% of life", static_cast<double>(keys[static_cast<size_t>(over)].at * 100.0f)).c_str());
    ImGui::PopID();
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
        bool changed = trackItems(c, mine, first != 0.0f ? first * 1.5f : field.hi * 0.25f);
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
        ImGui::TextDisabled("%s", c.random() ? tr("Between two curves") : tr("Over its life"));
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

bool burstRows(Emitter& emitter, const Field& field, bool iconFont) {
    std::vector<Burst>& list = *static_cast<std::vector<Burst>*>(at(emitter, field));
    bool changed = false;
    int remove = -1;
    form::label(tr(field.label), tr(field.tooltip));
    if (mkkit::iconButton(kIconAdd, tr("Add burst"), {.iconFont = iconFont})) {
        list.push_back({list.empty() ? 0.0f : std::min(list.back().at + 0.1f, std::max(emitter.duration, list.back().at)), 10u});
        changed = true;
    }
    for (int i = 0; i < static_cast<int>(list.size()); ++i) {
        Burst& b = list[static_cast<size_t>(i)];
        ImGui::PushID(i);
        const float width = form::label("", tr("When (s) and how many")), gap = ImGui::GetStyle().ItemInnerSpacing.x, half = std::max((width - moreWidth() - gap) * 0.5f, 1.0f);
        ImGui::SetNextItemWidth(half);
        // Between its neighbors, so that the rows stay in order while it is dragged
        const float lo = i ? list[static_cast<size_t>(i - 1)].at : 0.0f, hi = i + 1 < static_cast<int>(list.size()) ? list[static_cast<size_t>(i + 1)].at : std::max(emitter.duration, b.at);
        changed |= ImGui::DragFloat("##at", &b.at, 0.01f, lo, std::max(hi, lo + 0.001f), "%.2f s", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SameLine(0.0f, gap);
        ImGui::SetNextItemWidth(half);
        int count = static_cast<int>(b.count);
        if (ImGui::DragInt("##count", &count, 0.5f, 0, static_cast<int>(kMaxCount), "%d", ImGuiSliderFlags_AlwaysClamp)) b.count = static_cast<uint32_t>(count), changed = true;
        ImGui::SameLine();
        if (mkkit::iconButton(kIconRemove, tr("Remove burst"), {.iconFont = iconFont})) remove = i;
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

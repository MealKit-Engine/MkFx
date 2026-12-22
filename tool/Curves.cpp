#include "Curves.h"
#include "Strings.h"
#include "mkfx/Sim.h"

#include <mkkit/ColorPicker.h>
#include <mkkit/Form.h>
#include <mkkit/Style.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace mkfx::tool {
namespace form = mktool::form;
namespace {

constexpr float kGap = 0.01f; // least distance between two points, as a share of life

ImU32 imColor(Color c) { return IM_COL32(c.r(), c.g(), c.b(), c.a()); }
float rounded(float v) { return std::round(v * 1000.0f) / 1000.0f; } // short numbers in the file

// A new key at this share of life, in order; its point number, or 0 when there is no room between the neighbors
template <class Key>
int insertKey(std::vector<Key>& keys, Key key) {
    key.at = rounded(key.at);
    size_t i = 0;
    while (i < keys.size() && keys[i].at < key.at) ++i;
    const float lo = i ? keys[i - 1].at : 0.0f, hi = i < keys.size() ? keys[i].at : 1.0f;
    if (key.at - lo < kGap || hi - key.at < kGap) return 0;
    keys.insert(keys.begin() + static_cast<std::ptrdiff_t>(i), key);
    return static_cast<int>(i) + 1;
}

template <class Key>
void moveKey(std::vector<Key>& keys, int point, float at) {
    const size_t i = static_cast<size_t>(point - 1);
    const float lo = (i ? keys[i - 1].at : 0.0f) + kGap, hi = (i + 1 < keys.size() ? keys[i + 1].at : 1.0f) - kGap;
    if (lo <= hi) keys[i].at = std::clamp(rounded(at), lo, hi);
}

template <class Key>
bool isKey(const std::vector<Key>& keys, int point) {
    return point > 0 && point <= static_cast<int>(keys.size());
}

// Under a curve: where the picked point is, or how to use it. True when the place changed
template <class Key>
bool placeRow(std::vector<Key>& keys, int point) {
    form::label(tr("Point at"));
    float percent = point == 0 ? 0.0f : isKey(keys, point) ? keys[static_cast<size_t>(point - 1)].at * 100.0f : 100.0f;
    ImGui::BeginDisabled(!isKey(keys, point));
    const bool changed = ImGui::DragFloat("##at", &percent, 0.5f, 1.0f, 99.0f, "%.1f%%", ImGuiSliderFlags_AlwaysClamp);
    ImGui::EndDisabled();
    if (changed && isKey(keys, point)) moveKey(keys, point, percent / 100.0f);
    return changed;
}

} // namespace

bool sizeCurve(Effect& fx, int& point) {
    const float dpi = form::dpi(), pad = 8.0f * dpi;
    const ImVec2 a = ImGui::GetCursorScreenPos(), size(std::max(ImGui::GetContentRegionAvail().x, 4.0f * pad), 96.0f * dpi);
    ImGui::PushID("sizeCurve");
    ImGui::InvisibleButton("##curve", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    ImGui::SetItemTooltip("%s", tr("Size. Double-click to add a point, drag to move it, right-click to remove it.")); // on a point, its value (below)
    const bool hovered = ImGui::IsItemHovered(), held = ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left);
    // The scale holds still while a point is dragged; a drag past the top makes room when it is let go
    static float top = 1.0f;
    if (!held || ImGui::IsItemActivated()) {
        top = std::max({fx.sizeStart, fx.sizeEnd, 0.01f});
        for (const SizeKey& key : fx.sizeKeys) top = std::max(top, key.size);
        top *= 1.25f;
    }
    const float w = size.x - 2.0f * pad, h = size.y - 2.0f * pad;
    const auto toScreen = [&](SizeKey k) { return ImVec2(a.x + pad + w * k.at, a.y + pad + h * (1.0f - k.size / top)); };
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const SizeKey under{std::clamp((mouse.x - a.x - pad) / w, 0.0f, 1.0f), rounded(std::max((1.0f - (mouse.y - a.y - pad) / h) * top, 0.0f))};
    const auto points = [&] {
        std::vector<SizeKey> list{{0.0f, fx.sizeStart}};
        list.insert(list.end(), fx.sizeKeys.begin(), fx.sizeKeys.end());
        list.push_back({1.0f, fx.sizeEnd});
        return list;
    };
    std::vector<SizeKey> list = points();
    int over = -1;
    if (hovered && !held)
        for (int i = 0; i < static_cast<int>(list.size()); ++i) {
            const ImVec2 p = toScreen(list[static_cast<size_t>(i)]);
            if (std::hypot(p.x - mouse.x, p.y - mouse.y) < 9.0f * dpi) over = i;
        }
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        for (int i = 0; i < static_cast<int>(list.size()); ++i) {
            const ImVec2 p = toScreen(list[static_cast<size_t>(i)]);
            if (std::hypot(p.x - mouse.x, p.y - mouse.y) < 9.0f * dpi) over = i;
        }
        point = over;
    }
    bool changed = false;
    if (hovered && over < 0 && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        if (const int added = insertKey(fx.sizeKeys, under)) point = added, changed = true;
    } else if (over > 0 && isKey(fx.sizeKeys, over) && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        fx.sizeKeys.erase(fx.sizeKeys.begin() + over - 1);
        point = -1, changed = true;
    } else if (held && point >= 0 && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
        if (isKey(fx.sizeKeys, point)) {
            moveKey(fx.sizeKeys, point, under.at);
            fx.sizeKeys[static_cast<size_t>(point - 1)].size = under.size;
        } else (point == 0 ? fx.sizeStart : fx.sizeEnd) = under.size;
        changed = true;
    }
    list = points();

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(a, ImVec2(a.x + size.x, a.y + size.y), ImGui::GetColorU32(ImGuiCol_FrameBg), 4.0f * dpi);
    draw->PushClipRect(a, ImVec2(a.x + size.x, a.y + size.y), true);
    for (int i = 0; i <= 4; ++i) {
        const float x = a.x + pad + w * static_cast<float>(i) / 4.0f;
        draw->AddLine(ImVec2(x, a.y + pad), ImVec2(x, a.y + pad + h), ImGui::GetColorU32(mkkit::gray(6)));
    }
    draw->AddLine(ImVec2(a.x + pad, a.y + pad + h), ImVec2(a.x + pad + w, a.y + pad + h), ImGui::GetColorU32(mkkit::gray(6)));
    const ImU32 lineColor = ImGui::GetColorU32(form::accent());
    for (size_t i = 0; i + 1 < list.size(); ++i) draw->AddLine(toScreen(list[i]), toScreen(list[i + 1]), lineColor, 2.0f * dpi);
    for (int i = 0; i < static_cast<int>(list.size()); ++i) {
        const ImVec2 p = toScreen(list[static_cast<size_t>(i)]);
        draw->AddCircleFilled(p, (i == over ? 6.0f : 4.5f) * dpi, i == point ? lineColor : ImGui::GetColorU32(ImGuiCol_FrameBg));
        draw->AddCircle(p, (i == over ? 6.0f : 4.5f) * dpi, i == point ? ImGui::GetColorU32(ImGuiCol_Text) : lineColor, 0, 1.5f * dpi);
    }
    draw->PopClipRect();
    if (over >= 0 || (held && point >= 0)) {
        const SizeKey& k = list[static_cast<size_t>(over >= 0 ? over : point)];
        ImGui::SetTooltip("%s", trf("%.0f%% of life: %.3g m", k.at * 100.0f, k.size).c_str());
    }

    point = std::min(point, static_cast<int>(fx.sizeKeys.size()) + 1);
    if (point >= 0) {
        changed |= placeRow(fx.sizeKeys, point);
        form::label(tr("Size"));
        float& value = point == 0 ? fx.sizeStart : isKey(fx.sizeKeys, point) ? fx.sizeKeys[static_cast<size_t>(point - 1)].size : fx.sizeEnd;
        changed |= ImGui::DragFloat("##size", &value, 0.005f, 0.0f, 100.0f, "%.3g m", ImGuiSliderFlags_AlwaysClamp);
    }
    ImGui::PopID();
    return changed;
}

bool colorRamp(Effect& fx, int& point) {
    const float dpi = form::dpi(), pad = 8.0f * dpi, bar = 24.0f * dpi, handle = 6.0f * dpi;
    const ImVec2 a = ImGui::GetCursorScreenPos(), size(std::max(ImGui::GetContentRegionAvail().x, 4.0f * pad), bar + handle * 2.0f + 4.0f * dpi);
    ImGui::PushID("colorRamp");
    ImGui::InvisibleButton("##ramp", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    ImGui::SetItemTooltip("%s", tr("Color. Double-click to add a point, drag to move it, right-click to remove it."));
    const bool hovered = ImGui::IsItemHovered(), held = ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left);
    const float w = size.x - 2.0f * pad, x0 = a.x + pad;
    const float mouse = ImGui::GetIO().MousePos.x, at = std::clamp((mouse - x0) / w, 0.0f, 1.0f);
    const auto points = [&] {
        std::vector<ColorKey> list{{0.0f, fx.colorStart}};
        list.insert(list.end(), fx.colorKeys.begin(), fx.colorKeys.end());
        list.push_back({1.0f, fx.colorEnd});
        return list;
    };
    std::vector<ColorKey> list = points();
    int over = -1;
    if (hovered)
        for (int i = 0; i < static_cast<int>(list.size()); ++i)
            if (std::fabs(x0 + w * list[static_cast<size_t>(i)].at - mouse) < 9.0f * dpi) over = i;
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) point = over;
    bool changed = false;
    if (hovered && over < 0 && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        if (const int added = insertKey(fx.colorKeys, ColorKey{at, colorOverLife(fx, at)})) point = added, changed = true;
    } else if (isKey(fx.colorKeys, over) && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        fx.colorKeys.erase(fx.colorKeys.begin() + over - 1);
        point = -1, changed = true;
    } else if (held && isKey(fx.colorKeys, point) && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
        moveKey(fx.colorKeys, point, at);
        changed = true;
    }
    list = points();

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float cell = bar * 0.5f; // a checkerboard behind it shows the alpha
    for (int i = 0; static_cast<float>(i) * cell < w; ++i)
        for (int j = 0; j < 2; ++j)
            draw->AddRectFilled(ImVec2(x0 + static_cast<float>(i) * cell, a.y + static_cast<float>(j) * cell),
                                ImVec2(std::min(x0 + static_cast<float>(i + 1) * cell, x0 + w), a.y + static_cast<float>(j + 1) * cell),
                                ((i + j) & 1) ? IM_COL32(110, 110, 110, 255) : IM_COL32(70, 70, 70, 255));
    for (size_t i = 0; i + 1 < list.size(); ++i) {
        const ImU32 c0 = imColor(list[i].color), c1 = imColor(list[i + 1].color);
        draw->AddRectFilledMultiColor(ImVec2(x0 + w * list[i].at, a.y), ImVec2(x0 + w * list[i + 1].at, a.y + bar), c0, c1, c1, c0);
    }
    for (int i = 0; i < static_cast<int>(list.size()); ++i) {
        const ColorKey& k = list[static_cast<size_t>(i)];
        const ImVec2 c(x0 + w * k.at, a.y + bar + 3.0f * dpi + handle);
        const ImVec2 lo(c.x - handle, c.y - handle), hi(c.x + handle, c.y + handle);
        draw->AddRectFilled(lo, hi, imColor(Color::rgb(k.color.r(), k.color.g(), k.color.b())), 3.0f * dpi);
        draw->AddRect(lo, hi, ImGui::GetColorU32(i == point ? form::accent() : i == over ? mkkit::gray(12) : mkkit::gray(9)), 3.0f * dpi, 0, (i == point ? 2.0f : 1.0f) * dpi);
    }
    if (over >= 0) ImGui::SetTooltip("%s", trf("%.0f%% of life", list[static_cast<size_t>(over)].at * 100.0f).c_str());

    point = std::min(point, static_cast<int>(fx.colorKeys.size()) + 1);
    if (point >= 0) {
        changed |= placeRow(fx.colorKeys, point);
        form::label(tr("Color"));
        Color& c = point == 0 ? fx.colorStart : isKey(fx.colorKeys, point) ? fx.colorKeys[static_cast<size_t>(point - 1)].color : fx.colorEnd;
        changed |= colorField("##color", c);
    }
    ImGui::PopID();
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

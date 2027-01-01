// The lines and handles of the preview: where the emitters' particles start and where they go. The selected emitter's can be dragged
#include "App.h"
#include "Strings.h"

#include <mkkit/Form.h>

#include <algorithm>
#include <cmath>

namespace mkfx::tool {
namespace form = mktool::form;
namespace {

constexpr ImU32 kShape = IM_COL32(110, 150, 255, 0), kDirection = IM_COL32(255, 200, 80, 0), kPoint = IM_COL32(120, 220, 140, 0);
ImU32 faded(ImU32 color, int alpha) { return color | (static_cast<ImU32>(alpha) << IM_COL32_A_SHIFT); }

Vec3 plus(Vec3 a, Vec3 b, float s = 1.0f) { return {a.x + b.x * s, a.y + b.y * s, a.z + b.z * s}; }
float lengthOf(Vec3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
float rounded(float v) { return std::round(v * 100.0f) / 100.0f; } // short numbers in the file
Vec3 rounded(Vec3 v) { return {rounded(v.x), rounded(v.y), rounded(v.z)}; }

} // namespace

// The handles of an emitter, from the effect's place
std::vector<App::ViewHandle> App::handlesOf(const Emitter& e) const {
    std::vector<ViewHandle> list;
    Vec3 dir, u, v;
    shapeAxes(e, dir, u, v);
    const Vec3 o = e.offset;
    list.push_back({ViewHandle::Direction, plus(o, dir), trn("Direction: drag to turn it")});
    if (e.shape == Shape::Box || e.shape == Shape::Edge) list.push_back({ViewHandle::Size, plus(o, {e.shapeSize.x * 0.5f, e.shapeSize.y * 0.5f, e.shapeSize.z * 0.5f}), trn("Shape size: drag to change it")});
    else if (e.shape != Shape::Mesh) list.push_back({ViewHandle::Radius, plus(o, u, e.radius), trn("Radius: drag to change it")});
    if (e.attract != 0.0f) list.push_back({ViewHandle::Attract, e.attractTo, trn("The point particles are pulled to: drag to move it")});
    if (e.collide == Collide::Floor) list.push_back({ViewHandle::Floor, {1.0f, e.floor, 0.0f}, trn("Floor height: drag to change it")});
    return list;
}

bool App::dragHandle(Emitter& e, ViewHandle::What what, Vec3 to) {
    const Emitter before = e;
    if (what == ViewHandle::Direction || what == ViewHandle::Radius || what == ViewHandle::Size) to = plus(to, e.offset, -1.0f); // these are from the emitter
    switch (what) {
    case ViewHandle::None: break;
    case ViewHandle::Direction:
        if (const float len = lengthOf(to); len > 0.05f) e.direction = rounded({to.x / len, to.y / len, to.z / len});
        break;
    case ViewHandle::Radius: e.radius = rounded(lengthOf(to)); break;
    case ViewHandle::Size: {
        const Vec3 size = rounded({to.x * 2.0f, to.y * 2.0f, to.z * 2.0f});
        e.shapeSize = e.shape == Shape::Edge ? size : Vec3{std::fabs(size.x), std::fabs(size.y), std::fabs(size.z)};
        break;
    }
    case ViewHandle::Attract: e.attractTo = rounded(to); break;
    case ViewHandle::Floor: e.floor = rounded(to.y); break;
    }
    return !(e == before);
}

void App::drawGuides(ImDrawList& draw, const View& view, const Effect& fx) {
    const Vec3 origin = m_place;
    const auto line = [&](Vec3 p, Vec3 q, ImU32 color, float width) {
        ImVec2 sp, sq;
        float dp, dq;
        if (view.project(plus(origin, p), sp, dp) && view.project(plus(origin, q), sq, dq)) draw.AddLine(sp, sq, color, width);
    };
    const auto circle = [&](Vec3 center, Vec3 u, Vec3 v, float r, ImU32 color) {
        for (int i = 0; i < 32; ++i) {
            const float t0 = static_cast<float>(i) * 2.0f * kPi / 32.0f, t1 = static_cast<float>(i + 1) * 2.0f * kPi / 32.0f;
            line(plus(plus(center, u, std::cos(t0) * r), v, std::sin(t0) * r), plus(plus(center, u, std::cos(t1) * r), v, std::sin(t1) * r), color, 1.0f);
        }
    };
    const auto box = [&](Vec3 middle, Vec3 half, ImU32 color) {
        for (int i = 0; i < 12; ++i) { // an edge runs along `axis`, at one of the four corners across it
            const int axis = i / 4;
            const float a = i & 1 ? 1.0f : -1.0f, b = i & 2 ? 1.0f : -1.0f;
            const auto at = [&](float s) {
                return axis == 0 ? Vec3{half.x * s, half.y * a, half.z * b} : axis == 1 ? Vec3{half.x * a, half.y * s, half.z * b} : Vec3{half.x * a, half.y * b, half.z * s};
            };
            line(plus(middle, at(-1.0f)), plus(middle, at(1.0f)), color, 1.0f);
        }
    };
    for (int index = 0; index < static_cast<int>(fx.emitters.size()); ++index) {
        const Emitter& e = fx.emitters[static_cast<size_t>(index)];
        const bool selected = index == m_emitter;
        const Vec3 o = e.offset;
        const auto part = [&](Vec3 p, Vec3 q, ImU32 color, float width) { line(plus(o, p), plus(o, q), color, width); };
        const auto ring = [&](Vec3 center, Vec3 a, Vec3 b, float radius, ImU32 color) { circle(plus(o, center), a, b, radius, color); };
        const int alpha = selected ? 150 : 50;
        const ImU32 shape = faded(kShape, alpha);
        Vec3 dir, u, v;
        shapeAxes(e, dir, u, v);
        const float r = std::max(e.radius, 0.0f);
        const Vec3 half{e.shapeSize.x * 0.5f, e.shapeSize.y * 0.5f, e.shapeSize.z * 0.5f};
        switch (e.shape) {
        case Shape::Sphere:
        case Shape::Mesh:
            ring({}, {1, 0, 0}, {0, 1, 0}, r, shape), ring({}, {1, 0, 0}, {0, 0, 1}, r, shape), ring({}, {0, 1, 0}, {0, 0, 1}, r, shape);
            break;
        case Shape::Ring: ring({}, u, v, r, shape); break;
        case Shape::Cone: {
            ring({}, u, v, r, shape);
            const float open = r + std::clamp(e.spread, 0.0f, 1.0f) * 1.7f; // as the particles of the rim lean (mkfx/Sim.cpp)
            ring(dir, u, v, open, shape);
            for (const Vec3 side : {u, v, Vec3{-u.x, -u.y, -u.z}, Vec3{-v.x, -v.y, -v.z}}) part(plus({}, side, r), plus(dir, side, open), shape, 1.0f);
            break;
        }
        case Shape::Box: box(o, half, shape); break;
        case Shape::Edge: part({-half.x, -half.y, -half.z}, half, shape, 2.0f); break;
        }
        part({}, dir, faded(kDirection, alpha + 50), 2.0f);
        if (!selected) continue;
        if (e.attract != 0.0f) line({}, e.attractTo, faded(kPoint, 70), 1.0f);
        for (const Collider& c : e.colliders) { // from the effect's place, not the emitter's
            const ImU32 color = c.kill ? faded(IM_COL32(255, 110, 110, 0), 150) : faded(kPoint, 110);
            switch (c.shape) {
            case Collider::Shape::Plane: {
                const float len = lengthOf(c.size);
                if (len < 1e-6f) break;
                const Vec3 n{c.size.x / len, c.size.y / len, c.size.z / len};
                Emitter across;
                across.direction = n;
                Vec3 d, a, b;
                shapeAxes(across, d, a, b);
                for (int i = -2; i <= 2; ++i) {
                    const float s = static_cast<float>(i) * 0.5f;
                    line(plus(plus(c.at, a, s), b, -1.0f), plus(plus(c.at, a, s), b, 1.0f), color, 1.0f);
                    line(plus(plus(c.at, b, s), a, -1.0f), plus(plus(c.at, b, s), a, 1.0f), color, 1.0f);
                }
                line(c.at, plus(c.at, n, 0.3f), color, 2.0f);
                break;
            }
            case Collider::Shape::Sphere:
                circle(c.at, {1, 0, 0}, {0, 1, 0}, c.size.x, color), circle(c.at, {1, 0, 0}, {0, 0, 1}, c.size.x, color), circle(c.at, {0, 1, 0}, {0, 0, 1}, c.size.x, color);
                break;
            case Collider::Shape::Box:
                box(c.at, {c.size.x * 0.5f, c.size.y * 0.5f, c.size.z * 0.5f}, color);
                break;
            }
        }
        if (e.collide == Collide::Floor)
            for (int i = -2; i <= 2; ++i) {
                const float at = static_cast<float>(i) * 0.5f;
                line({at, e.floor, -1}, {at, e.floor, 1}, faded(kPoint, 60), 1.0f), line({-1, e.floor, at}, {1, e.floor, at}, faded(kPoint, 60), 1.0f);
            }
    }
}

// On top of the particles, for the mouse. True while one is held or under the mouse: the camera doesn't turn then
bool App::drawHandles(ImDrawList& draw, const View& view, Doc& doc, bool hovered) {
    if (!m_guides || m_showA || m_emitter >= static_cast<int>(doc.fx.emitters.size())) {
        m_held = {};
        return false;
    }
    Emitter& e = doc.fx.emitters[static_cast<size_t>(m_emitter)];
    const float dpi = form::dpi();
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const std::vector<ViewHandle> list = handlesOf(e);
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) m_held = {};
    ViewHandle over;
    float nearest = 10.0f * dpi, depth = 0.0f;
    for (const ViewHandle& h : list) {
        ImVec2 at;
        float d;
        if (!view.project(plus(m_place, h.at), at, d)) continue;
        const float away = std::hypot(at.x - mouse.x, at.y - mouse.y);
        if (hovered && m_held.what == ViewHandle::None && away < nearest) nearest = away, over = h, depth = d;
    }
    if (over.what != ViewHandle::None && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) m_held = over, m_heldDepth = depth;
    if (m_held.what != ViewHandle::None && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
        std::vector<Doc> before = m_docs;
        const Vec3 to = view.under(mouse, m_heldDepth);
        const bool changed = dragHandle(e, m_held.what, {to.x - m_place.x, to.y - m_place.y, to.z - m_place.z});
        noteEdit(changed, std::move(before));
    }
    for (const ViewHandle& h : list) {
        ImVec2 at;
        float d;
        if (!view.project(plus(m_place, h.at), at, d)) continue;
        const bool big = h.what == over.what || h.what == m_held.what;
        const ImU32 color = h.what == ViewHandle::Direction ? kDirection : h.what == ViewHandle::Attract || h.what == ViewHandle::Floor ? kPoint : kShape;
        draw.AddCircleFilled(at, (big ? 6.5f : 4.5f) * dpi, faded(color, 255));
        draw.AddCircle(at, (big ? 6.5f : 4.5f) * dpi, IM_COL32(0, 0, 0, 160), 0, 1.0f * dpi);
    }
    if (over.what != ViewHandle::None && m_held.what == ViewHandle::None) ImGui::SetTooltip("%s", tr(over.tip));
    return over.what != ViewHandle::None || m_held.what != ViewHandle::None;
}

} // namespace mkfx::tool

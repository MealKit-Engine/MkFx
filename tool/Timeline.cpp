// The time of the preview: playing, holding, moving and scrubbing an effect, and the [Timeline] panel with a row per emitter
#include "App.h"
#include "Strings.h"

#include <mkkit/Controls.h>
#include <mkkit/Form.h>
#include <mkkit/Style.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace mkfx::tool {
namespace form = mktool::form;
namespace {

constexpr const char* kIconTimeline = "\xEE\xB6\x83"; // timeline
constexpr const char* kIconShow = "\xEE\x97\xB2";     // eye
constexpr const char* kIconHide = "\xEE\x97\xB5";     // eye_off
constexpr float kScrubStep = 1.0f / 60.0f;
constexpr int kKeepEvery = 30;         // scrub steps between two states to go back to
constexpr float kLongestShown = 60.0f; // s
constexpr float kMotionRadius = 1.5f;  // m

float rounded(float v) { return std::round(v * 100.0f) / 100.0f; }

} // namespace

// ---------------------------------------------------------------- Playing

// What the preview runs: the edits or, while comparing, what they are compared with; hidden emitters run on unseen, so that the others stay the same
Effect App::previewed(const Doc& doc) const {
    Effect fx = doc.fx;
    if (m_showA) {
        const auto kept = m_keptA.find(doc.name);
        fx = kept != m_keptA.end() ? kept->second : doc.saved;
    }
    for (Emitter& e : fx.emitters) {
        if (!hidden(doc, e.name)) continue;
        e.size = Curve{0.0f};
        e.color = Gradient{Color::rgb(0, 0, 0, 0)};
        std::erase_if(e.bindings, [](const Binding& b) { return b.field == "size" || b.field == "color"; });
    }
    return fx;
}

bool App::hidden(const Doc& doc, const std::string& emitter) const {
    const auto has = [&](const std::set<std::string>& set, const std::string& name) { return set.contains(doc.name + "." + name); };
    const bool anySolo = std::any_of(doc.fx.emitters.begin(), doc.fx.emitters.end(), [&](const Emitter& e) { return has(m_solo, e.name); });
    return anySolo ? !has(m_solo, emitter) : has(m_muted, emitter);
}

void App::prepare(Simulation& sim) {
    const float ground = -m_height;
    sim.collider = [ground](Vec3 from, Vec3 to, Hit& hit) { return meetGround(ground, from, to, hit); };
    sim.meshes = [this](const std::string& file) { return m_shapes.get(file); };
    sim.setQuality(m_quality);
}

// The preview's simulation holds one effect, number 0; an edit changes the particles already in flight
void App::showInPreview(const Effect& fx) {
    prepare(m_sim);
    if (!m_shown) m_sim.add(fx);
    else if (*m_shown == fx) return;
    else m_sim.set(0, fx);
    m_shown = fx;
    ++m_edits;
    m_states.clear();
    if (m_scrubbed && m_paused) scrub(m_playTime); // the same moment of the changed effect
}

Vec3 App::motionAt(double time) const {
    const float way = static_cast<float>(time) * m_motionSpeed;
    if (m_motion == Motion::Circle) return {std::sin(way / kMotionRadius) * kMotionRadius, 0.0f, std::cos(way / kMotionRadius) * kMotionRadius};
    if (m_motion == Motion::Line) { // there and back, over 4 m
        const float at = std::fmod(way, 8.0f);
        return {at < 4.0f ? at - 2.0f : 6.0f - at, 0.0f, 0.0f};
    }
    return {};
}

void App::clearPreview() {
    m_sim.clear();
    m_reacting.clear();
    m_sound.stop();
}

void App::react(float late) {
    const Reaction* r = m_reactionOn ? reaction() : nullptr;
    if (!r) return;
    m_reacting.play(*r, m_place, m_strength);
    if (late > 0.0f) {
        m_reacting.step(late);
        return;
    }
    if (!m_soundOn || r->sound.empty()) return;
    std::string error;
    if (!m_sound.play(r->sound, !r->positionFrom.empty(), m_place, r->soundParam, m_strength, error) && error != m_soundError)
        m_notices.warn(trf("The sound of %s isn't played: %s", r->name.c_str(), tr((m_soundError = error).c_str())));
}

void App::play() {
    Doc* d = current();
    if (!d) return;
    showInPreview(previewed(*d));
    if (m_scrubbed) m_sim.clear(), m_reacting.clear(); // what the scrubbing left
    m_scrubbed = false;
    m_sim.gpu = !m_simple && m_view.gpuParticles(); // not while scrubbing: only the graphics card knows where those are
    if (loops(*m_shown)) m_sim.stop(m_handle); // it would go on beside the new one
    m_place = motionAt(m_motionTime);
    m_handle = m_sim.play(0, m_place, {}, m_strength);
    m_sinceBurst = 0.0f;
    m_playTime = 0.0f;
    m_previewOf = m_selected;
    react(0.0f);
}

void App::advance(float step) {
    m_reacting.step(step);
    if (m_reacting.stopped()) return; // a hit stop
    m_motionTime += step;
    m_place = motionAt(m_motionTime);
    m_sim.move(m_handle, m_place);
    m_sim.setStrength(m_handle, m_strength);
    m_sim.step(step);
    m_playTime += step;
    m_sinceBurst += step;
}

// The effect as it is this long after its start. Always the same picture for the same time: it runs from the start with the same random numbers
void App::scrub(float time) {
    const Doc* d = current();
    if (!d) return;
    m_paused = m_scrubbed = true;
    if (m_states.empty()) {
        Simulation sim;
        prepare(sim);
        m_shown = previewed(*d);
        sim.add(*m_shown);
        m_handle = sim.play(0, motionAt(0.0), {}, m_strength);
        m_states.emplace(0, std::move(sim));
    }
    const int target = static_cast<int>(std::lround(std::clamp(time, 0.0f, kLongestShown) / kScrubStep));
    const auto from = std::prev(m_states.upper_bound(target));
    m_sim = from->second;
    for (int i = from->first; i < target; ++i) {
        m_sim.move(m_handle, motionAt((i + 1) * static_cast<double>(kScrubStep)));
        m_sim.step(kScrubStep);
        if ((i + 1) % kKeepEvery == 0) m_states.emplace(i + 1, m_sim);
    }
    m_playTime = time;
    m_motionTime = target * static_cast<double>(kScrubStep);
    m_place = motionAt(m_motionTime);
    m_sinceBurst = time;
    m_reacting.clear();
    react(std::max(time, 1e-4f));
}

// ---------------------------------------------------------------- [Timeline]

void App::drawTimeline() {
    bool* open = m_shell.dock.panel("Timeline"); // nullptr: closed
    if (!open) return;
    if (!ImGui::Begin(panelTitle(kIconTimeline, "Timeline").c_str(), open)) {
        ImGui::End();
        return;
    }
    Doc* d = current();
    if (!d || d->fx.emitters.empty()) {
        mkkit::emptyState(tr("Select or add an effect."));
        ImGui::End();
        return;
    }
    Effect& fx = d->fx;
    const float dpi = form::dpi(), names = std::min(190.0f * dpi, ImGui::GetContentRegionAvail().x * 0.4f), rowHeight = ImGui::GetFrameHeight() + 4.0f * dpi;
    // The scale holds still while something is dragged
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) m_timeSpan = std::clamp(playLength(fx) * 1.05f, 0.25f, kLongestShown);
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    const float x0 = corner.x + names + 8.0f * dpi, width = std::max(ImGui::GetContentRegionAvail().x - names - 16.0f * dpi, 20.0f);
    const auto xOf = [&](float t) { return x0 + width * t / m_timeSpan; };
    const float mouseTime = std::max((ImGui::GetIO().MousePos.x - x0) / width * m_timeSpan, 0.0f);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 lineColor = ImGui::GetColorU32(mkkit::gray(6)), textColor = ImGui::GetColorU32(ImGuiCol_TextDisabled);

    // The ruler, where the mouse picks the moment that is shown
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(trf("%.2f s", static_cast<double>(m_playTime)).c_str());
    ImGui::SetCursorScreenPos(ImVec2(x0, corner.y));
    ImGui::InvisibleButton("##ruler", ImVec2(width, ImGui::GetFrameHeight()));
    ImGui::SetItemTooltip("%s", tr("Drag to see the effect at a moment. Play goes on from the start."));
    if (ImGui::IsItemActive()) scrub(std::min(mouseTime, m_timeSpan));
    float every = 0.05f; // round numbers, not closer than 56 px
    for (const float next : {0.1f, 0.25f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f, 20.0f})
        if (width * every / m_timeSpan < 56.0f * dpi) every = next;
    const float bottom = corner.y + ImGui::GetFrameHeight() + rowHeight * static_cast<float>(fx.emitters.size()) + 6.0f * dpi;
    for (int i = 0; static_cast<float>(i) * every <= m_timeSpan; ++i) {
        const float x = xOf(static_cast<float>(i) * every);
        draw->AddLine(ImVec2(x, corner.y + ImGui::GetFrameHeight() * 0.6f), ImVec2(x, bottom), lineColor);
        draw->AddText(ImVec2(x + 4.0f * dpi, corner.y), textColor, trf("%g s", static_cast<double>(static_cast<float>(i) * every)).c_str());
    }

    std::vector<Doc> before = m_docs;
    bool changed = false;
    for (int i = 0; i < static_cast<int>(fx.emitters.size()); ++i) {
        Emitter& e = fx.emitters[static_cast<size_t>(i)];
        const std::string key = d->name + "." + e.name;
        ImGui::PushID(i);
        const float y = corner.y + ImGui::GetFrameHeight() + 6.0f * dpi + rowHeight * static_cast<float>(i);
        // Seen or not, alone or not, the name
        ImGui::SetCursorScreenPos(ImVec2(corner.x, y));
        const bool muted = m_muted.contains(key), solo = m_solo.contains(key), unseen = hidden(*d, e.name);
        if (mkkit::iconButton(unseen ? kIconHide : kIconShow, muted ? tr("Show in the preview") : tr("Hide in the preview"), {.iconFont = iconFont})) {
            if (!m_muted.erase(key)) m_muted.insert(key);
        }
        ImGui::SameLine(0.0f, 2.0f * dpi);
        if (form::segment("S", solo) && !m_solo.erase(key)) m_solo.insert(key);
        ImGui::SetItemTooltip("%s", tr("Show only this one in the preview"));
        ImGui::SameLine(0.0f, 6.0f * dpi);
        const float room = corner.x + names - ImGui::GetCursorScreenPos().x;
        if (ImGui::Selectable("##name", i == m_emitter, 0, ImVec2(std::max(room, 1.0f), ImGui::GetFrameHeight()))) m_emitter = i;
        const ImVec2 at = ImGui::GetItemRectMin();
        ImGui::RenderTextEllipsis(draw, ImVec2(at.x + 4.0f * dpi, at.y + ImGui::GetStyle().FramePadding.y), ImVec2(at.x + room, at.y + ImGui::GetFrameHeight()), at.x + room, e.name.c_str(), nullptr, nullptr);

        // From when to when it makes particles, and how long the last of them live. Played by another emitter's particles: from the first of those on
        float start = e.delay;
        size_t source = static_cast<size_t>(i);
        for (size_t step = 0; step < fx.emitters.size(); ++step) {
            const int from = sourceOf(fx, source);
            if (from < 0) break;
            const Emitter& s = fx.emitters[static_cast<size_t>(from)];
            start += s.delay + (fx.emitters[source].when == When::Birth ? 0.0f : s.lifetime * (1.0f - std::clamp(s.lifetimeRandom, 0.0f, 1.0f)));
            source = static_cast<size_t>(from);
        }
        const float offset = start - e.delay;
        const bool runs = e.rate > 0.0f || e.distance > 0.0f || !e.bursts.empty() || e.loop == Loop::Yes;
        const float length = runs ? e.duration : 0.0f;
        const float top = y + 3.0f * dpi, low = y + rowHeight - 5.0f * dpi, a = xOf(start), b = std::max(xOf(start + length), a + 4.0f * dpi);
        const float fade = xOf(std::min(start + length + e.lifetime, m_timeSpan));
        const float dim = unseen ? 0.35f : 1.0f;
        draw->PushClipRect(ImVec2(x0, y), ImVec2(x0 + width, y + rowHeight), true);
        const ImU32 strong = ImGui::GetColorU32(form::accent(0.35f * dim)), none = ImGui::GetColorU32(form::accent(0.0f));
        if (fade > b) draw->AddRectFilledMultiColor(ImVec2(b, top), ImVec2(fade, low), strong, none, none, strong);
        draw->AddRectFilled(ImVec2(a, top), ImVec2(b, low), ImGui::GetColorU32(form::accent((i == m_emitter ? 0.9f : 0.6f) * dim)), 3.0f * dpi);
        if (e.loop == Loop::Yes) draw->AddText(ImVec2(b + 4.0f * dpi, top), textColor, tr("again and again"));
        draw->PopClipRect();

        // Drag its end, a burst, or all of it. offset: what the emitters before it take
        const auto grip = [&](const char* id, float lo, float hi, const char* tooltip, ImGuiMouseCursor cursor) {
            ImGui::SetCursorScreenPos(ImVec2(lo, top));
            ImGui::SetNextItemAllowOverlap();
            ImGui::InvisibleButton(id, ImVec2(std::max(hi - lo, 1.0f), low - top));
            if (ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetMouseCursor(cursor);
            ImGui::SetItemTooltip("%s", tooltip);
            if (ImGui::IsItemActivated()) m_emitter = i, m_grabbed = mouseTime;
            return ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 1.0f);
        };
        if (grip("##move", a, std::max(b, a + 8.0f * dpi), trf("%s: starts at %.2f s", e.name.c_str(), static_cast<double>(start)).c_str(), ImGuiMouseCursor_ResizeAll)) {
            const float delay = rounded(std::max(e.delay + mouseTime - m_grabbed, 0.0f));
            if (delay != e.delay) m_grabbed += delay - e.delay, e.delay = delay, changed = true;
        }
        if (runs && grip("##end", b - 3.0f * dpi, b + 5.0f * dpi, trf("Duration: %.2f s", static_cast<double>(e.duration)).c_str(), ImGuiMouseCursor_ResizeEW)) {
            const float duration = std::max(rounded(mouseTime - offset - e.delay), 0.05f);
            if (duration != e.duration) e.duration = duration, changed = true;
        }
        for (int k = 0; k < static_cast<int>(e.bursts.size()); ++k) {
            Burst& burst = e.bursts[static_cast<size_t>(k)];
            const float x = xOf(start + burst.at);
            ImGui::PushID(k);
            if (grip("##burst", x - 5.0f * dpi, x + 5.0f * dpi, trf("%u particles at %.2f s", burst.count, static_cast<double>(burst.at)).c_str(), ImGuiMouseCursor_ResizeEW)) {
                // Between its neighbors: the file has them in order
                const float lo = k ? e.bursts[static_cast<size_t>(k - 1)].at : 0.0f, hi = k + 1 < static_cast<int>(e.bursts.size()) ? e.bursts[static_cast<size_t>(k + 1)].at : e.duration;
                const float to = std::clamp(rounded(mouseTime - start), lo, std::max(lo, hi));
                if (to != burst.at) burst.at = to, changed = true;
            }
            ImGui::PopID();
            const float middle = (top + low) * 0.5f, r = 5.0f * dpi;
            draw->AddQuadFilled(ImVec2(x - r, middle), ImVec2(x, middle - r), ImVec2(x + r, middle), ImVec2(x, middle + r), ImGui::GetColorU32(ImGuiCol_Text));
        }
        ImGui::PopID();
    }
    noteEdit(changed, std::move(before));
    ImGui::SetCursorScreenPos(ImVec2(corner.x, bottom));
    ImGui::Dummy(ImVec2(1.0f, 1.0f));
    // The moment that is shown; an effect that goes on without an end leaves it at the right edge
    const float now = xOf(std::min(m_playTime, m_timeSpan));
    draw->AddLine(ImVec2(now, corner.y), ImVec2(now, bottom), ImGui::GetColorU32(mkkit::warning()), 1.5f * dpi);
    ImGui::End();
}

} // namespace mkfx::tool

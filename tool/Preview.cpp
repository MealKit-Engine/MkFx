// The [Preview] panel: the effect as the game draws it (GameView), or simply through ImGui where that can't be, with the reaction that plays it
#include "App.h"
#include "Library.h"
#include "ProjectFiles.h"
#include "Strings.h"

#include <mkcontract/Files.h>
#include <mkkit/Controls.h>
#include <mkkit/Form.h>
#include <mkkit/Style.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace mkfx::tool {
namespace form = mktool::form;
namespace {

constexpr const char* kIconPlay = "\xEF\x98\x85";       // play
constexpr const char* kIconPause = "\xEF\x96\xA1"; // pause
constexpr const char* kIconRepeat = "\xEF\x85\xB1"; // arrow_repeat_all
constexpr const char* kIconCompare = "\xEE\xAD\xA0"; // split_vertical: A/B
constexpr const char* kIconGuides = "\xEF\x9E\x81"; // target: start sphere and direction
constexpr const char* kIconGrid = "\xEE\x86\x9C"; // border_all
constexpr const char* kIconMore = "\xEE\xA0\xA4"; // more_horizontal
constexpr const char* kIconStop = "\xEF\x9C\xAA";       // stop: clear the particles
constexpr const char* kIconPreview = "\xEF\x8D\x99";    // desktop: Preview
constexpr const char* kIconReaction = "\xEE\x98\x98";   // flash
constexpr const char* kIconSound = "\xEE\xAD\x82";      // speaker_2
constexpr const char* kIconOverdraw = "\xEF\x9E\x92";   // stack

constexpr int kSoftSteps = 32;           // disc textures per softness step
constexpr int kDiscSize = 64;
constexpr double kStillEvery = 0.25; // seconds between two pictures while nothing moves: a file may have changed
constexpr double kReadEvery = 5.0;   // seconds between two looks at the .feedback files
constexpr const char* kBehindKinds[] = {".scene", ".glb", ".gltf"};

// The engine's one premultiplied blend: normal particles carry their alpha, additive ones alpha 0
void blendLikeTheGame(SDL_Texture* t) {
    const SDL_BlendMode premultiplied = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD,
                                                                   SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD);
    if (!SDL_SetTextureBlendMode(t, premultiplied)) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
    SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
}

} // namespace

// A small picture of the effect: a burst seen from the front, a third into its life, on the preview's dark
namespace {

// What a picture is made from: few particles, so that many pictures cost little
Effect small(const Effect& fx) {
    Effect few = fx;
    const bool looping = loops(few);
    for (Emitter& e : few.emitters) {
        e.count = std::clamp(e.count, looping ? 0u : 1u, 64u);
        if (looping) e.prewarm = 0.0f; // it is played on long enough to fill
    }
    return few;
}

// The box these are in, seen from the front
struct Box {
    float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
    void add(std::vector<Drawn>& drawn) {
        for (Drawn& d : drawn) {
            if (d.flat) d.flat = false, d.axis = {}; // seen from the front, one that lies flat would be a line
            const float at[2] = {d.position.x, d.position.y}, half = d.size * (d.look && d.look->draw == Draw::Distortion ? 0.52f : 0.35f); // the soft edge may be cut
            const float along[2] = {std::fabs(d.axis.x), std::fabs(d.axis.y)};
            for (int k = 0; k < 2; ++k) lo[k] = std::min(lo[k], at[k] - half - along[k]), hi[k] = std::max(hi[k], at[k] + half + along[k]);
        }
    }
    void into(float (&center)[2], float& extent) const {
        const bool empty = lo[0] > hi[0];
        for (int k = 0; k < 2; ++k) center[k] = empty ? 0.0f : (lo[k] + hi[k]) * 0.5f;
        extent = empty ? 1.0f : std::max({hi[0] - lo[0], hi[1] - lo[1], 0.05f});
    }
};

// How much there is to see: the moment with the most is the picture New effect shows
float seen(const std::vector<Drawn>& drawn) {
    float sum = 0.0f;
    for (const Drawn& d : drawn)
        sum += static_cast<float>(d.color.a()) * std::sqrt(static_cast<float>(d.color.r()) + d.color.g() + d.color.b() + 40.0f) * d.size * (d.size + std::hypot(d.axis.x, d.axis.y));
    return sum;
}

} // namespace

void App::effectPicture(ImDrawList& draw, ImVec2 min, float size, const std::string& key, const Effect& fx) {
    Thumb& t = m_thumbs[key];
    if (!t.made || !(t.fx == fx)) {
        t.made = true;
        t.fx = fx;
        t.drawn.clear();
        const Effect few = small(fx);
        const bool looping = loops(few), offered = key.starts_with("?new ");
        const float life = std::min(playLength(few) * (looping || offered ? 0.8f : 0.35f), 10.0f);
        const int steps = std::clamp(static_cast<int>(life * 60.0f), 1, 120);
        const auto start = [&] {
            t.sim = Simulation{};
            t.sim.meshes = [this](const std::string& file) { return m_shapes.get(file); };
            const uint32_t added = t.sim.add(few);
            if (looping) t.sim.play(added, Vec3{}); // held, or it would stop after a round
            else t.sim.spawn(added, Vec3{});
        };
        start();
        int until = steps;
        if (offered) { // find the best moment first, then run to it again
            float best = -1.0f;
            std::vector<Drawn> now;
            for (int i = 0; i < steps; ++i) {
                t.sim.step(life / static_cast<float>(steps));
                if (looping && i < steps / 3) continue; // still filling
                now.clear();
                t.sim.draw(now);
                if (const float amount = seen(now); amount > best) best = amount, until = i + 1;
            }
            start();
        }
        for (int i = 0; i < until; ++i) t.sim.step(life / static_cast<float>(steps));
        t.sim.draw(t.drawn);
        Box box;
        box.add(t.drawn);
        box.into(t.center, t.extent);
    }
    drawThumb(draw, min, size, t, key.starts_with("?new "));
}

void App::livePicture(ImDrawList& draw, ImVec2 min, float size, const std::string& key, const Effect& fx) {
    Thumb& t = m_playing;
    const Effect few = small(fx);
    const auto start = [&] {
        t.sim = Simulation{};
        t.sim.meshes = [this](const std::string& file) { return m_shapes.get(file); };
        const uint32_t added = t.sim.add(few);
        if (loops(few)) t.sim.play(added, Vec3{});
        else t.sim.spawn(added, Vec3{});
        m_liveTime = 0.0f;
    };
    if (m_liveKey != key || !(t.fx == fx)) {
        m_liveKey = key;
        t.fx = fx;
        m_liveLength = std::clamp(playLength(few), 0.3f, 6.0f);
        // The box of the whole play, so that the picture doesn't zoom while it runs
        start();
        Box box;
        for (int i = 0; i < 60; ++i) {
            t.sim.step(m_liveLength / 60.0f);
            t.drawn.clear();
            t.sim.draw(t.drawn);
            box.add(t.drawn);
        }
        box.into(t.center, t.extent);
        start();
    }
    const float step = std::min(ImGui::GetIO().DeltaTime, 0.05f);
    if (!loops(few) && m_liveTime >= m_liveLength + 0.3f) start();
    t.sim.step(step);
    m_liveTime += step;
    t.drawn.clear();
    t.sim.draw(t.drawn);
    Box flat;
    flat.add(t.drawn); // lays the flat ones up
    drawThumb(draw, min, size, t, true);
}

void App::drawThumb(ImDrawList& draw, ImVec2 min, float size, const Thumb& t, bool offered) {
    const ImVec2 max(min.x + size, min.y + size);
    draw.AddRectFilled(min, max, offered ? IM_COL32(40, 44, 56, 255) : IM_COL32(18, 20, 26, 255), size * 0.14f); // lighter: dark particles show
    draw.PushClipRect(min, max, true);
    const float scale = size * 0.94f / t.extent;
    const Place place = [&](Vec3 p, ImVec2& at, float& pixels) {
        at = ImVec2(min.x + size * 0.5f + (p.x - t.center[0]) * scale, min.y + size * 0.5f - (p.y - t.center[1]) * scale);
        pixels = scale;
        return true;
    };
    for (const Drawn& p : t.drawn) {
        Drawn d = p;
        if (offered) d.size = std::max(d.size, t.extent * 0.045f); // a speck in a wide effect still shows
        drawParticle(draw, d, place);
    }
    draw.PopClipRect();
}

// One particle without the game's renderer: a soft disc or its picture, flat and in its own color
void App::drawParticle(ImDrawList& draw, const Drawn& p, const Place& place) {
    const Emitter* e = p.look;
    ImVec2 c;
    float pixels;
    if (!place(p.position, c, pixels)) return;
    const float half = std::max(p.size * 0.5f * pixels, 0.6f);
    const float alpha = p.color.a() / 255.0f;
    if (e && e->draw == Draw::Distortion) { // there is nothing to bend
        draw.AddCircle(c, half, IM_COL32(150, 170, 200, static_cast<int>(alpha * 160.0f)), 0, 1.5f);
        return;
    }
    const ImU32 plain = IM_COL32(p.color.r(), p.color.g(), p.color.b(), p.color.a());
    if (e && e->draw == Draw::Mesh) {
        const float s = std::sin(p.rotation), co = std::cos(p.rotation), r = half * 0.7f;
        draw.AddTriangleFilled(ImVec2(c.x + s * r, c.y - co * r), ImVec2(c.x + co * r, c.y + s * r), ImVec2(c.x - (co + s) * 0.7f * r, c.y - (s - co) * 0.7f * r), plain);
        return;
    }
    const bool additive = p.blend == Blend::Add;
    SDL_Texture* tex = e && !e->texture.empty() ? fileTexture(e->texture, additive) : nullptr;
    const bool picture = tex != nullptr;
    if (!tex) tex = discTexture(p.softness, additive);
    if (!tex) return;
    ImU32 color = IM_COL32(static_cast<int>(p.color.r() * alpha + 0.5f), static_cast<int>(p.color.g() * alpha + 0.5f),
                           static_cast<int>(p.color.b() * alpha + 0.5f), p.color.a());
    if (p.blend == Blend::Multiply) // black, the more the darker its color is
        color = IM_COL32(0, 0, 0, static_cast<int>(alpha * (255.0f - static_cast<float>(p.color.r() + p.color.g() + p.color.b()) / 3.0f)));
    ImVec2 q[4]; // left bottom, right bottom, right top, left top
    if (p.flat) { // its corners in the world, as the renderer builds them
        const Vec3 n = p.axis;
        Vec3 x = std::fabs(n.y) > 0.99f ? Vec3{n.y, -n.x, 0.0f} : Vec3{n.z, 0.0f, -n.x}; // (0,0,1) or (0,1,0) x n
        const float len = std::sqrt(x.x * x.x + x.y * x.y + x.z * x.z);
        if (len < 1e-5f) return;
        x = {x.x / len, x.y / len, x.z / len};
        const Vec3 y{n.y * x.z - n.z * x.y, n.z * x.x - n.x * x.z, n.x * x.y - n.y * x.x};
        const float s = std::sin(p.rotation), co = std::cos(p.rotation), h = p.size * 0.5f, up = p.tall ? p.sizeEnd * 0.5f : h;
        const float corners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (int i = 0; i < 4; ++i) {
            const float cx = corners[i][0] * h, cy = corners[i][1] * up, a = cx * co - cy * s, b = cx * s + cy * co;
            float pixelsThere;
            if (!place({p.position.x + x.x * a + y.x * b, p.position.y + x.y * a + y.y * b, p.position.z + x.z * a + y.z * b}, q[i], pixelsThere)) return;
        }
    }
    ImVec2 from, to;
    float pixelsFrom, pixelsTo;
    const bool along = !p.flat && (p.axis.x != 0.0f || p.axis.y != 0.0f || p.axis.z != 0.0f);
    if (along) {
        if (!place({p.position.x - p.axis.x, p.position.y - p.axis.y, p.position.z - p.axis.z}, from, pixelsFrom) ||
            !place({p.position.x + p.axis.x, p.position.y + p.axis.y, p.position.z + p.axis.z}, to, pixelsTo))
            return;
        ImVec2 way(to.x - from.x, to.y - from.y);
        const float length = std::hypot(way.x, way.y);
        way = length > 0.01f ? ImVec2(way.x / length, way.y / length) : ImVec2(0, -1);
        const float a = std::max(p.size * 0.5f * pixelsFrom, 0.6f), b = std::max(p.sizeEnd * 0.5f * pixelsTo, 0.6f);
        const ImVec2 side(-way.y, way.x);
        q[0] = ImVec2(from.x - side.x * a, from.y - side.y * a), q[1] = ImVec2(from.x + side.x * a, from.y + side.y * a);
        q[2] = ImVec2(to.x + side.x * b, to.y + side.y * b), q[3] = ImVec2(to.x - side.x * b, to.y - side.y * b);
    } else if (!p.flat) {
        const float s = std::sin(p.rotation), co = std::cos(p.rotation);
        const float corners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (int i = 0; i < 4; ++i) {
            const float cx = corners[i][0], cy = corners[i][1] * (p.tall && p.size > 0.0f ? p.sizeEnd / p.size : 1.0f);
            const float x = cx * co - cy * s, y = cx * s + cy * co;
            q[i] = ImVec2(c.x + x * half, c.y - y * half);
        }
    }
    float uv[4] = {0, 0, 1, 1};
    if (picture) std::copy(p.cell, p.cell + 4, uv);
    else if (p.segment) uv[1] = uv[3] = 0.5f; // soft across only, so that pieces meet
    draw.AddImageQuad(ImTextureRef(static_cast<void*>(tex)), q[0], q[1], q[2], q[3], ImVec2(uv[0], uv[3]), ImVec2(uv[2], uv[3]), ImVec2(uv[2], uv[1]), ImVec2(uv[0], uv[1]), color);
}

SDL_Texture* App::fileTexture(const std::string& file, bool additive) {
    const auto [at, isNew] = m_files.try_emplace({file, additive}, nullptr);
    if (!isNew || !renderer) return at->second;
    Image image;
    std::string error;
    if (!loadImage(mkcontract::joinPath(m_project, "assets/" + file), image, error)) {
        const LibraryPicture* built = libraryPictureOf(file); // of a preset not made yet: drawn as it will be
        if (!built) return nullptr;
        image = drawLibraryPicture(built->id);
    }
    for (size_t i = 0; i < image.rgba.size(); i += 4) {
        for (size_t c = 0; c < 3; ++c) image.rgba[i + c] = static_cast<uint8_t>(image.rgba[i + c] * image.rgba[i + 3] / 255);
        if (additive) image.rgba[i + 3] = 0;
    }
    SDL_Texture* t = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, static_cast<int>(image.width), static_cast<int>(image.height));
    if (!t) return nullptr;
    SDL_UpdateTexture(t, nullptr, image.rgba.data(), static_cast<int>(image.width * 4));
    blendLikeTheGame(t);
    return at->second = t;
}

void App::clearPictures() {
    for (auto& [key, texture] : m_files)
        if (texture) SDL_DestroyTexture(texture);
    m_files.clear();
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
    blendLikeTheGame(t);
    m_discs[step] = t;
    return t;
}

// ---------------------------------------------------------------- With the game's renderer

void App::readReactionsOf(const std::string& effect) {
    if (m_reactionsOf == effect && m_time - m_reactionsRead < kReadEvery) return;
    if (m_reactionsOf != effect) m_reactionName.clear();
    m_reactionsOf = effect, m_reactionsRead = m_time;
    m_reactions = projectReactions(m_project, effect);
}

const Reaction* App::reaction() const {
    for (const Reaction& r : m_reactions)
        if (r.name == m_reactionName) return &r;
    return m_reactions.empty() ? nullptr : &m_reactions[0];
}

// False: there is no renderer (m_viewWhy), or the person wants the simple preview
bool App::drawGame(ImDrawList& draw, ImVec2 a, ImVec2 size, const View& view) {
    if (m_simple || !renderer) return false;
    if (!std::exchange(m_viewTried, true) && m_view.init(m_viewWhy)) m_view.setProject(m_project);
    if (!m_view.ready()) return false;
    const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
    Drawing now;
    now.width = static_cast<uint32_t>(std::clamp(size.x * scale.x, 8.0f, 4096.0f)), now.height = static_cast<uint32_t>(std::clamp(size.y * scale.y, 8.0f, 4096.0f));
    if (m_picture && ImGui::IsMouseDown(ImGuiMouseButton_Left)) now.width = m_pictureOf.width, now.height = m_pictureOf.height; // the panel's edge is being dragged
    now.eye = view.eye, now.forward = view.forward;
    now.edits = m_edits, now.time = m_playTime, now.particles = m_sim.particles().size();
    ViewSettings& s = now.settings;
    s.behind = m_behind, s.file = m_behindFile;
    const Color backgrounds[] = {Color::rgb(18, 20, 26), Color::rgb(92, 96, 104), Color::rgb(214, 218, 224)};
    s.background = backgrounds[m_background];
    s.fog = m_fog, s.exposure = m_exposure, s.toneMapping = m_toneMapping, s.softFade = m_softFade, s.shadows = m_shadows;
    s.overdraw = m_overdraw, s.grid = m_grid, s.ground = -m_height;
    if (!m_picture || !(now == m_pictureOf) || !m_reacting.idle() || m_time - m_pictureTime >= kStillEvery) {
        const bool other = !m_picture || now.width != m_pictureOf.width || now.height != m_pictureOf.height;
        if (!m_view.draw(m_sim, view, now.width, now.height, s, m_reacting.frame(cameraTarget()), m_pixels)) {
            if (++m_viewFailed < 30) return m_picture != nullptr;
            m_viewWhy = tr("the graphics card gave no pictures");
            m_view.shutdown();
            return false;
        }
        m_viewFailed = 0;
        if (other || m_pixels.width != now.width || m_pixels.height != now.height) {
            if (m_picture) SDL_DestroyTexture(m_picture);
            m_picture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, static_cast<int>(m_pixels.width), static_cast<int>(m_pixels.height));
            if (!m_picture) return false;
            SDL_SetTextureBlendMode(m_picture, SDL_BLENDMODE_NONE);
        }
        SDL_UpdateTexture(m_picture, nullptr, m_pixels.rgba.data(), static_cast<int>(m_pixels.width * 4));
        m_pictureOf = std::move(now);
        m_pictureTime = m_time;
    }
    draw.AddImage(ImTextureRef(static_cast<void*>(m_picture)), a, ImVec2(a.x + size.x, a.y + size.y));
    return true;
}

// What the colors of the overdraw view say
void App::drawLegend(ImDrawList& draw, ImVec2 at) const {
    const float dpi = form::dpi(), side = ImGui::GetTextLineHeight();
    draw.AddText(at, IM_COL32(255, 255, 255, 200), tr("How often a pixel is drawn"));
    at.y += side + 4.0f * dpi;
    for (const Heat& h : kHeat) {
        if (h.layers <= 0.0f) continue;
        const std::string text = std::to_string(static_cast<int>(h.layers));
        draw.AddRectFilled(at, ImVec2(at.x + side, at.y + side), IM_COL32(h.color[0], h.color[1], h.color[2], 255), 2.0f * dpi);
        draw.AddText(ImVec2(at.x + side + 4.0f * dpi, at.y), IM_COL32(255, 255, 255, 200), text.c_str());
        at.x += side + ImGui::CalcTextSize(text.c_str()).x + 14.0f * dpi;
    }
}

// How many particles there were over the last frames, in the corner `corner` is the lower right one of
void App::drawCounts(ImDrawList& draw, ImVec2 corner) const {
    const float dpi = form::dpi(), width = 180.0f * dpi, height = 48.0f * dpi;
    const ImVec2 from(corner.x - width, corner.y - height);
    const float most = std::max(1.0f, *std::max_element(m_counts.begin(), m_counts.end()));
    draw.AddRectFilled(from, corner, IM_COL32(0, 0, 0, 120), 4.0f * dpi);
    std::vector<ImVec2> points;
    points.reserve(m_counts.size());
    for (size_t i = 0; i < m_counts.size(); ++i)
        points.emplace_back(from.x + width * static_cast<float>(i) / static_cast<float>(m_counts.size() - 1), corner.y - (height - ImGui::GetTextLineHeight()) * (m_counts[i] / most));
    draw.AddPolyline(points.data(), static_cast<int>(points.size()), ImGui::GetColorU32(ImGuiCol_PlotLines), 0, 1.5f * dpi);
    const std::string text = trf("%d particles, at most %d", static_cast<int>(m_counts.back()), static_cast<int>(most));
    draw.AddText(ImVec2(from.x + 4.0f * dpi, from.y), IM_COL32(255, 255, 255, 220), text.c_str());
}

void App::drawPreviewOptions() {
    const auto row = [](const char* name) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(name);
        ImGui::SameLine(110.0f * form::dpi());
        ImGui::SetNextItemWidth(180.0f * form::dpi());
    };
    row(tr("Repeat every"));
    form::slider("##interval", &m_interval, 0.1f, 5.0f, "%.2f s");
    row(tr("Strength"));
    form::slider("##strength", &m_strength, 0.0f, 1.0f, "%.2f");
    ImGui::SetItemTooltip("%s", tr("The feedback row's strength: scales the particle count"));
    row(tr("Speed"));
    form::slider("##speed", &m_timeScale, 0.05f, 2.0f, "%.2fx");
    row(tr("Quality"));
    if (form::slider("##quality", &m_quality, 0.0f, 1.0f, "%.2f")) m_states.clear();
    ImGui::SetItemTooltip("%s", tr("Share of the particles, as a low graphics preset of the game leaves them"));
    row(tr("Moves"));
    form::beginSegments();
    const char* motions[] = {trn("Still"), trn("In a circle"), trn("To and fro")};
    for (int i = 0; i < 3; ++i)
        if (form::segment(tr(motions[i]), static_cast<int>(m_motion) == i)) m_motion = static_cast<Motion>(i), m_states.clear();
    form::endSegments();
    if (m_motion != Motion::Still) {
        row(tr("Moving speed"));
        if (form::slider("##motion", &m_motionSpeed, 0.1f, 20.0f, "%.1f m/s")) m_states.clear();
    }
    row(tr("Count graph"));
    mkkit::checkbox("##counts", &m_countShown);
    ImGui::SetItemTooltip("%s", tr("A graph of how many particles there are, in the corner of the preview"));
    row(tr("Height"));
    if (form::slider("##height", &m_height, 0.0f, 3.0f, "%.2f m")) m_states.clear();
    ImGui::SetItemTooltip("%s", tr("Above the ground, which particles that collide with the world bounce off"));
    row(tr("Background"));
    form::beginSegments();
    const char* backgrounds[] = {trn("Dark"), trn("Gray"), trn("Light")};
    for (int i = 0; i < 3; ++i)
        if (form::segment(tr(backgrounds[i]), m_background == i)) m_background = i;
    form::endSegments();
    // What the game's renderer adds
    ImGui::Separator();
    if (!m_view.ready()) {
        ImGui::PushTextWrapPos(300.0f * form::dpi());
        ImGui::TextDisabled("%s", trf("A simple preview: %s", tr(m_viewWhy.c_str())).c_str());
        ImGui::PopTextWrapPos();
    } else {
        row(tr("Drawn by"));
        form::beginSegments();
        if (form::segment(tr("The game's renderer"), !m_simple) && m_simple) m_simple = false, clearPreview();
        ImGui::SetItemTooltip("%s", m_view.device().c_str());
        if (form::segment(tr("Simple"), m_simple) && !m_simple) m_simple = true, clearPreview();
        ImGui::SetItemTooltip("%s", tr("Flat pictures, for a slow graphics card"));
        form::endSegments();
        ImGui::BeginDisabled(m_simple);
        row(tr("Behind it"));
        const char* names[] = {trn("Nothing"), trn("Floor and boxes")};
        if (ImGui::BeginCombo("##behind", m_behind == ViewSettings::Behind::File ? m_behindFile.c_str() : tr(names[static_cast<size_t>(m_behind)]))) {
            for (int i = 0; i < 2; ++i)
                if (ImGui::Selectable(tr(names[i]), static_cast<int>(m_behind) == i)) m_behind = static_cast<ViewSettings::Behind>(i);
            if (ImGui::IsWindowAppearing()) m_assetNames = assetFiles(m_project, {std::begin(kBehindKinds), std::end(kBehindKinds)});
            for (const std::string& file : m_assetNames)
                if (ImGui::Selectable(file.c_str(), m_behind == ViewSettings::Behind::File && m_behindFile == file)) m_behind = ViewSettings::Behind::File, m_behindFile = file;
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("%s", tr("A model or a scene of the project shows how the effect looks in its place"));
        row(tr("Fog"));
        form::slider("##fog", &m_fog, 0.0f, 0.3f, "%.3f");
        row(tr("Exposure"));
        form::slider("##exposure", &m_exposure, -4.0f, 4.0f, "%+.1f EV");
        mkkit::checkbox(tr("Tone mapping"), &m_toneMapping);
        ImGui::SameLine();
        mkkit::checkbox(tr("Soft fade"), &m_softFade);
        ImGui::SameLine();
        mkkit::checkbox(tr("Shadows"), &m_shadows);
        ImGui::EndDisabled();
    }
    ImGui::Separator();
    row(tr("Reaction"));
    const Reaction* now = reaction();
    if (ImGui::BeginCombo("##reaction", !m_reactionOn ? tr("Not played") : now ? now->name.c_str() : tr("No reaction plays this effect"))) {
        if (ImGui::Selectable(tr("Not played"), !m_reactionOn)) m_reactionOn = false, m_reacting.clear(), m_sound.stop();
        for (const Reaction& r : m_reactions)
            if (ImGui::Selectable(r.name.c_str(), m_reactionOn && now && r.name == now->name)) m_reactionOn = true, m_reactionName = r.name;
        ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("%s", tr("What the project's .feedback files play with the effect: sound, light, shake, flash, hit stop and shockwave"));
    row(tr("Volume"));
    if (form::slider("##volume", &m_volume, 0.0f, 1.0f, "%.2f")) m_sound.setVolume(m_volume);
    ImGui::Separator();
    m_shell.commands.menuItem("Reset camera");
}

void App::drawPreview(double dt) {
    bool* open = m_shell.dock.panel("Preview"); // nullptr: closed
    if (!open) return;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    const bool visible = ImGui::Begin(panelTitle(kIconPreview, "Preview").c_str(), open);
    ImGui::PopStyleVar();
    Doc* d = current();
    // The particles follow the selected effect; another one selected: start over with it
    if (m_previewOf != m_selected) {
        clearPreview();
        m_scrubbed = false;
        m_previewOf = m_selected;
        m_sinceBurst = 1e9f;
    }
    if (d) readReactionsOf(d->name);
    if (d && !m_paused) {
        const float step = static_cast<float>(std::min(dt, 0.1)) * m_timeScale; // the engine clamps a frame to 0.1 s too
        showInPreview(previewed(*d));
        advance(step);
        constexpr size_t kCounts = 240;
        if (m_counts.size() >= kCounts) m_counts.erase(m_counts.begin());
        m_counts.push_back(static_cast<float>(m_sim.particles().size()));
        if (m_loop && m_sinceBurst >= std::max(m_interval, 0.05f) && !(loops(*m_shown) && m_sim.alive(m_handle))) play();
    }
    if (!visible) {
        ImGui::End();
        return;
    }
    const float pad = ImGui::GetStyle().WindowPadding.x;
    // Toolbar
    ImGui::SetCursorPos(ImVec2(pad, ImGui::GetCursorPosY() + pad * 0.5f));
    ImGui::BeginDisabled(!d);
    if (mkkit::iconButton(kIconPlay, tr("Play"), {.iconFont = iconFont})) play();
    if (ImGui::BeginPopupContextItem("##playctx")) {
        m_shell.commands.menuItem("Play", false, kIconPlay);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (mkkit::iconButton(kIconStop, tr("Clear particles"), {.iconFont = iconFont})) clearPreview();
    if (ImGui::BeginPopupContextItem("##clearctx")) {
        m_shell.commands.menuItem("Clear particles", false, kIconStop);
        ImGui::EndPopup();
    }
    ImGui::EndDisabled();
    const auto toggle = [this](const char* glyph, const char* command, const char* name, bool on) {
        ImGui::SameLine();
        if (mkkit::iconButton(glyph, name, {.iconFont = iconFont, .shortcut = m_shell.commands.shortcutOf(command).c_str(), .active = on})) m_shell.commands.run(command);
        ImGui::PushID(command);
        if (ImGui::BeginPopupContextItem("##ctx")) {
            m_shell.commands.menuItem(command, on, glyph);
            ImGui::EndPopup();
        }
        ImGui::PopID();
    };
    toggle(kIconPause, "Pause", tr("Pause"), m_paused);
    toggle(kIconRepeat, "Repeat bursts", tr("Repeat bursts"), m_loop);
    toggle(kIconCompare, "Compare with A", tr("Compare with A (the saved file, or what Keep this as A kept)"), m_showA);
    ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 2.0f);
    ImGui::Dummy(ImVec2(0.0f, 0.0f));
    toggle(kIconGuides, "Guides", tr("Guides"), m_guides);
    toggle(kIconGrid, "Grid", tr("Grid"), m_grid);
    if (m_view.ready() && !m_simple) toggle(kIconOverdraw, "Overdraw", tr("Overdraw: how often each pixel is drawn"), m_overdraw);
    if (!m_reactions.empty()) {
        ImGui::SameLine(0.0f, ImGui::GetStyle().ItemSpacing.x * 2.0f);
        ImGui::Dummy(ImVec2(0.0f, 0.0f));
        toggle(kIconReaction, "Play the reaction", tr("Play the reaction: the light, shake and flash the game plays with the effect"), m_reactionOn);
        toggle(kIconSound, "Sound", tr("Sound of the reaction"), m_soundOn);
    }
    // What is set now and then waits behind one button at the right end
    ImGui::SameLine(ImGui::GetWindowWidth() - pad - ImGui::GetFrameHeight());
    if (mkkit::iconButton(kIconMore, tr("Preview options"), {.iconFont = iconFont})) ImGui::OpenPopup("##options");
    if (ImGui::BeginPopup("##options")) {
        drawPreviewOptions();
        ImGui::EndPopup();
    }

    // Viewport
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::GetContentRegionAvail();
    if (size.x < 8.0f || size.y < 8.0f) {
        ImGui::End();
        return;
    }
    const ImVec2 b(a.x + size.x, a.y + size.y);
    ImGui::InvisibleButton("##viewport", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    if (ImGui::IsItemActive() && m_held.what == ViewHandle::None) {
        // Turns the camera; with the middle button or Shift it slides; with Ctrl it takes the effect along
        const ImGuiIO& io = ImGui::GetIO();
        const ImVec2 delta = io.MouseDelta;
        const bool move = io.KeyCtrl && ImGui::IsMouseDown(ImGuiMouseButton_Left);
        if (move || io.KeyShift || ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
            const View now = makeView(m_yaw, m_pitch, m_distance, a, b, cameraTarget());
            float depth = m_distance;
            if (ImVec2 at; move && !now.project(m_place, at, depth)) depth = m_distance;
            const float x = delta.x * depth / now.focal, y = -delta.y * depth / now.focal;
            const Vec3 by{now.right.x * x + now.up.x * y, now.right.y * x + now.up.y * y, now.right.z * x + now.up.z * y};
            if (delta.x != 0.0f || delta.y != 0.0f) {
                if (move) moveEffect(by);
                else m_pan = {m_pan.x - by.x, m_pan.y - by.y, m_pan.z - by.z};
            }
        } else {
            m_yaw -= delta.x * 0.008f;
            m_pitch = std::clamp(m_pitch + delta.y * 0.008f, -1.45f, 1.45f);
        }
    }
    if (ImGui::IsItemHovered()) {
        const float wheel = ImGui::GetIO().MouseWheel;
        if (wheel != 0.0f) m_distance = std::clamp(m_distance * std::pow(0.88f, wheel), 0.5f, 60.0f);
    }
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(a, b, true);
    const ImU32 backgroundColor[] = {IM_COL32(18, 20, 26, 255), IM_COL32(92, 96, 104, 255), IM_COL32(214, 218, 224, 255)};
    const View view = makeView(m_yaw, m_pitch, m_distance, a, b, cameraTarget());
    if (d) showInPreview(previewed(*d));
    m_sound.update(dt, view.eye, view.forward);
    const bool game = drawGame(*draw, a, size, view);
    if (!game) draw->AddRectFilled(a, b, backgroundColor[m_background]);
    const ImU32 lineColor = m_background == 2 ? IM_COL32(0, 0, 0, 40) : IM_COL32(255, 255, 255, 28);
    const auto line = [&](Vec3 p, Vec3 q, ImU32 color, float width) {
        ImVec2 sp, sq;
        float dp, dq;
        if (view.project(p, sp, dp) && view.project(q, sq, dq)) draw->AddLine(sp, sq, color, width);
    };
    if (m_grid && !game) // 1 m ground grid, 10 m across
        for (int i = -5; i <= 5; ++i) {
            line(Vec3{static_cast<float>(i), -m_height, -5}, Vec3{static_cast<float>(i), -m_height, 5}, lineColor, i == 0 ? 2.0f : 1.0f);
            line(Vec3{-5, -m_height, static_cast<float>(i)}, Vec3{5, -m_height, static_cast<float>(i)}, lineColor, i == 0 ? 2.0f : 1.0f);
        }
    if (d && m_guides) drawGuides(*draw, view, m_showA ? previewed(*d) : d->fx);
    m_drawn.clear();
    if (d && !game) m_sim.draw(m_drawn);
    const Place place = [&](Vec3 p, ImVec2& at, float& pixels) {
        float depth;
        if (!view.project(p, at, depth)) return false;
        pixels = view.focal / depth;
        return true;
    };
    for (const Drawn& p : m_drawn) drawParticle(*draw, p, place);
    if (d) drawHandles(*draw, view, *d, hovered);
    const ImU32 textColor = m_background == 2 ? IM_COL32(0, 0, 0, 160) : IM_COL32(255, 255, 255, 150);
    if (!d) {
        const char* hint = tr("Select or add an effect.");
        const ImVec2 ts = ImGui::CalcTextSize(hint);
        draw->AddText(ImVec2((a.x + b.x - ts.x) * 0.5f, (a.y + b.y - ts.y) * 0.5f), textColor, hint);
    }
    if (d && m_showA) {
        const char* what = m_keptA.contains(d->name) ? tr("A: the kept state") : tr("A: the saved file");
        draw->AddText(ImVec2(a.x + pad, a.y + pad), textColor, what);
    }
    if (m_countShown && m_counts.size() > 1) drawCounts(*draw, ImVec2(b.x - pad, b.y - pad));
    if (game && m_overdraw) drawLegend(*draw, ImVec2(a.x + pad, b.y - pad - ImGui::GetTextLineHeight() * 2.0f - 4.0f * form::dpi()));
    // Says so in the view itself when this isn't the game's picture, and why
    if (!game && d && (m_simple || !m_view.ready())) {
        const std::string text = m_simple || m_viewWhy.empty() ? std::string(tr("Simple preview")) : trf("A simple preview: %s", tr(m_viewWhy.c_str()));
        const float dpi = form::dpi(), wrap = std::max(size.x * 0.6f, 120.0f * dpi);
        const ImVec2 ts = ImGui::CalcTextSize(text.c_str(), nullptr, false, wrap), inside(8.0f * dpi, 4.0f * dpi);
        const ImVec2 from(b.x - pad - ts.x - 2.0f * inside.x, a.y + pad), to(b.x - pad, a.y + pad + ts.y + 2.0f * inside.y);
        draw->AddRectFilled(from, to, IM_COL32(0, 0, 0, 190), ImGui::GetStyle().FrameRounding);
        draw->AddText(nullptr, 0.0f, ImVec2(from.x + inside.x, from.y + inside.y), ImGui::GetColorU32(mkkit::warning()), text.c_str(), nullptr, wrap);
        if (hovered && ImGui::IsMouseHoveringRect(from, to))
            ImGui::SetTooltip("%s", tr("Not as the game draws it: soft discs and flat pictures, without its lighting, distortion or shaders."));
    }
    if (game && !m_view.problem().empty())
        draw->AddText(nullptr, 0.0f, ImVec2(a.x + pad, a.y + pad + ImGui::GetTextLineHeightWithSpacing()), ImGui::GetColorU32(mkkit::warning()), m_view.problem().c_str(), nullptr, size.x - 2.0f * pad);
    if (hovered && d && !(game && m_overdraw)) { // how to get around, while the mouse is there
        const char* help = tr("Drag: turn. Middle button or Shift drag: slide. Ctrl drag: move the effect. F: frame. Home: reset.");
        draw->AddText(nullptr, 0.0f, ImVec2(a.x + pad, b.y - pad - ImGui::GetTextLineHeight()), textColor, help, nullptr, size.x - 2.0f * pad);
    }
    draw->PopClipRect();
    ImGui::End();
}

void App::frameSelected() {
    const Doc* d = current();
    if (!d || m_emitter >= static_cast<int>(d->fx.emitters.size())) return;
    const Emitter& e = d->fx.emitters[static_cast<size_t>(m_emitter)];
    // Where its particles get to, played by itself
    Effect alone;
    alone.params = d->fx.params;
    alone.emitters = {e};
    alone.emitters[0].from.clear();
    alone.emitters[0].count = std::min(e.count, 256u);
    Simulation sim;
    prepare(sim);
    const Vec3 origin{m_place.x + e.offset.x, m_place.y + e.offset.y, m_place.z + e.offset.z};
    sim.play(sim.add(alone), m_place, {}, m_strength);
    float lo[3] = {origin.x, origin.y, origin.z}, hi[3] = {origin.x, origin.y, origin.z};
    std::vector<Drawn> drawn;
    for (int i = 0; i < 40; ++i) {
        sim.step(std::clamp(playLength(alone), 0.4f, 3.0f) / 40.0f);
        drawn.clear();
        sim.draw(drawn);
        for (const Drawn& p : drawn) {
            const float at[3] = {p.position.x, p.position.y, p.position.z};
            for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], at[k] - p.size * 0.5f), hi[k] = std::max(hi[k], at[k] + p.size * 0.5f);
        }
    }
    const Vec3 center{(lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f, (lo[2] + hi[2]) * 0.5f};
    const float radius = std::max(0.5f * std::sqrt((hi[0] - lo[0]) * (hi[0] - lo[0]) + (hi[1] - lo[1]) * (hi[1] - lo[1]) + (hi[2] - lo[2]) * (hi[2] - lo[2])), 0.3f);
    m_pan = {center.x - kTarget.x, center.y - kTarget.y, center.z - kTarget.z};
    m_distance = std::clamp(radius / std::sin(kFov * 0.5f), 0.5f, 60.0f);
}

} // namespace mkfx::tool

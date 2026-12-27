#include "Reaction.h"

#include "ProjectFiles.h"

#include <mkcontract/Files.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace mkfx::tool {
namespace {

std::string_view trimmed(std::string_view s) {
    const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string_view::npos ? std::string_view() : s.substr(a, b - a + 1);
}

bool readNumber(std::string_view text, float& out) {
    float v = 0.0f;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), v);
    if (error != std::errc() || end != text.data() + text.size() || !std::isfinite(v)) return false;
    out = v;
    return true;
}

bool readColor(std::string_view text, Color& out) {
    uint32_t v = 0;
    if ((text.size() != 7 && text.size() != 9) || text[0] != '#') return false;
    const auto [end, error] = std::from_chars(text.data() + 1, text.data() + text.size(), v, 16);
    if (error != std::errc() || end != text.data() + text.size()) return false;
    if (text.size() == 7) v = v << 8 | 0xFFu;
    out = Color::rgb(static_cast<uint8_t>(v >> 24), static_cast<uint8_t>(v >> 16), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v));
    return true;
}

bool readVector(std::string_view text, Vec3& out) {
    Vec3 v;
    for (float* to : {&v.x, &v.y, &v.z}) {
        text = trimmed(text);
        const size_t end = std::min(text.find_first_of(" \t,"), text.size());
        if (!readNumber(text.substr(0, end), *to)) return false;
        text.remove_prefix(std::min(end + 1, text.size()));
    }
    out = v;
    return true;
}

void readField(Reaction& r, std::string_view key, std::string_view value) {
    const std::pair<const char*, float*> numbers[] = {
        {"strengthFull", &r.strengthFull}, {"shake", &r.shake}, {"shakeSeconds", &r.shakeSeconds}, {"shakeFrequency", &r.shakeFrequency},
        {"shakeRange", &r.shakeRange}, {"flash", &r.flash}, {"flashSeconds", &r.flashSeconds}, {"hitStop", &r.hitStop}, {"light", &r.light},
        {"lightRange", &r.lightRange}, {"lightSeconds", &r.lightSeconds}, {"bloomKick", &r.bloomKick}, {"exposureKick", &r.exposureKick},
        {"kickSeconds", &r.kickSeconds}, {"shockwave", &r.shockwave}, {"shockwaveRadius", &r.shockwaveRadius},
        {"shockwaveSeconds", &r.shockwaveSeconds}, {"shockwaveWidth", &r.shockwaveWidth}};
    const std::pair<const char*, std::string*> texts[] = {{"effect", &r.effect}, {"sound", &r.sound}, {"soundParam", &r.soundParam}, {"positionFrom", &r.positionFrom}};
    for (const auto& [name, to] : numbers)
        if (key == name) readNumber(value, *to);
    for (const auto& [name, to] : texts)
        if (key == name) *to = value;
    if (key == "flashColor") readColor(value, r.flashColor);
    if (key == "lightColor") readColor(value, r.lightColor);
    if (key == "lightOffset") readVector(value, r.lightOffset);
}

// 1 at the start, 0 when its time is over
float left(double age, float seconds) { return seconds > 0.0f ? std::max(1.0f - static_cast<float>(age) / seconds, 0.0f) : 0.0f; }

} // namespace

Vec3 linearColor(Color c) {
    const auto channel = [](uint8_t v) {
        const float s = static_cast<float>(v) / 255.0f;
        return s * s;
    };
    return {channel(c.r()), channel(c.g()), channel(c.b())};
}

std::vector<Reaction> readReactions(std::string_view text) {
    std::vector<Reaction> out;
    while (!text.empty()) {
        const size_t end = std::min(text.find('\n'), text.size());
        const std::string_view line = trimmed(text.substr(0, end));
        text.remove_prefix(std::min(end + 1, text.size()));
        if (line.empty() || line[0] == '#' || line[0] == '@') continue;
        const size_t space = std::min(line.find_first_of(" \t"), line.size());
        const std::string_view key = line.substr(0, space), value = trimmed(line.substr(space));
        if (key == "reaction") out.emplace_back().name = value;
        else if (!out.empty()) readField(out.back(), key, value);
    }
    return out;
}

std::vector<Reaction> projectReactions(const std::string& project, const std::string& effect) {
    std::vector<Reaction> out;
    std::string text;
    for (const std::string& file : assetFiles(project, {".feedback"}))
        if (mkcontract::readFile(mkcontract::joinPath(project, "assets/" + file), text))
            for (Reaction& r : readReactions(text))
                if (r.effect == effect) out.push_back(std::move(r));
    return out;
}

void ReactionPlayer::play(const Reaction& reaction, Vec3 position, float strength) {
    if (m_running.size() >= 32) m_running.erase(m_running.begin());
    m_running.push_back({reaction, position, strength, static_cast<float>(m_shakes++) * 1.7f, m_time});
    if (reaction.hitStop > 0.0f) m_stopUntil = std::max(m_stopUntil, m_time + reaction.hitStop);
}

void ReactionPlayer::step(float dt) {
    m_time += dt;
    std::erase_if(m_running, [&](const Running& r) {
        return m_time - r.start >= std::max({r.what.shakeSeconds, r.what.flashSeconds, r.what.lightSeconds, r.what.kickSeconds, r.what.shockwaveSeconds});
    });
}

ReactionFrame ReactionPlayer::frame(Vec3 focus) const {
    ReactionFrame f;
    for (const Running& r : m_running) {
        const Reaction& w = r.what;
        const double age = m_time - r.start;
        const float t = static_cast<float>(age);
        if (const float rest = left(age, w.shakeSeconds); w.shake > 0.0f && rest > 0.0f) {
            float amount = w.shake * r.strength * rest * rest;
            const float dx = r.position.x - focus.x, dy = r.position.y - focus.y, dz = r.position.z - focus.z;
            if (w.shakeRange > 0.0f) amount *= std::clamp(1.0f - std::sqrt(dx * dx + dy * dy + dz * dz) / w.shakeRange, 0.0f, 1.0f);
            const float a = 6.28318531f * w.shakeFrequency * t + r.phase;
            f.shake.x += std::sin(a) * amount, f.shake.y += std::sin(a * 1.31f + 1.1f) * amount, f.shake.z += std::sin(a * 0.87f + 2.3f) * amount;
        }
        if (const float amount = std::clamp(w.flash * r.strength, 0.0f, 1.0f) * left(age, w.flashSeconds); amount > f.tintAmount)
            f.tintAmount = amount, f.tint = linearColor(w.flashColor);
        if (const float rest = left(age, w.lightSeconds); w.light > 0.0f && rest > 0.0f) {
            const float power = w.light * r.strength * rest * rest;
            const Vec3 c = linearColor(w.lightColor), o = w.lightOffset;
            f.lights.push_back({{r.position.x + o.x, r.position.y + o.y, r.position.z + o.z}, {c.x * power, c.y * power, c.z * power}, w.lightRange});
        }
        if (const float rest = left(age, w.kickSeconds); rest > 0.0f) {
            f.bloom = std::max(f.bloom, w.bloomKick * r.strength * rest);
            if (const float e = w.exposureKick * r.strength * rest; std::abs(e) > std::abs(f.exposure)) f.exposure = e;
        }
        if (const float rest = left(age, w.shockwaveSeconds); w.shockwave > 0.0f && rest > 0.0f)
            f.rings.push_back({r.position, w.shockwaveRadius * std::max(1.0f - rest * rest, 0.02f), w.shockwave * r.strength * rest, w.shockwaveWidth});
    }
    return f;
}

} // namespace mkfx::tool

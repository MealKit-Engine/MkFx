#include "mkfx/Effect.h"

#include "mkfx/Sim.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <system_error>

namespace mkfx {
namespace {

#define MKFX_FIELD(key, kind, label, tip, group, lo, hi, log) {#key, Kind::kind, label, tip, group, lo, hi, log, offsetof(Effect, key)}

std::string_view trim(std::string_view t) {
    while (!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.remove_prefix(1);
    while (!t.empty() && (t.back() == ' ' || t.back() == '\t' || t.back() == '\r')) t.remove_suffix(1);
    return t;
}

// The engine's parseFloats: values separated by spaces, nothing else after them
bool parseFloats(std::string_view text, float* out, int count) {
    const char* p = text.data();
    const char* const end = p + text.size();
    for (int i = 0; i < count; ++i) {
        while (p < end && (*p == ' ' || *p == '\t')) ++p;
        if (p < end && *p == '+') ++p;
        const std::from_chars_result r = std::from_chars(p, end, out[i]);
        if (r.ec != std::errc{}) return false;
        p = r.ptr;
    }
    while (p < end && (*p == ' ' || *p == '\t')) ++p;
    return p == end;
}

void writeFloats(std::string& out, const float* values, int count) {
    for (int i = 0; i < count; ++i) {
        if (i) out += ' ';
        char text[32];
        const float v = values[i] == 0.0f ? 0.0f : values[i]; // -0 becomes 0
        const std::to_chars_result r = std::to_chars(text, text + sizeof(text), v);
        out.append(text, r.ptr);
    }
}

std::string colorText(Color c) {
    char text[16];
    if (c.a() == 0xFF) std::snprintf(text, sizeof(text), "#%02X%02X%02X", c.r(), c.g(), c.b());
    else std::snprintf(text, sizeof(text), "#%02X%02X%02X%02X", c.r(), c.g(), c.b(), c.a());
    return text;
}

bool parseColor(std::string_view text, Color& out) {
    if ((text.size() != 7 && text.size() != 9) || text[0] != '#') return false;
    uint32_t h = 0;
    const std::from_chars_result r = std::from_chars(text.data() + 1, text.data() + text.size(), h, 16);
    if (r.ec != std::errc{} || r.ptr != text.data() + text.size()) return false;
    const bool alpha = text.size() == 9;
    const uint32_t cr = alpha ? h >> 24 : h >> 16, cg = (alpha ? h >> 16 : h >> 8) & 0xFF, cb = (alpha ? h >> 8 : h) & 0xFF;
    const uint32_t ca = alpha ? h & 0xFF : 0xFF;
    out = Color::rgb(static_cast<uint8_t>(cr & 0xFF), static_cast<uint8_t>(cg), static_cast<uint8_t>(cb), static_cast<uint8_t>(ca));
    return true;
}

// The first word of rest, which moves on to the one after it
std::string_view nextWord(std::string_view& rest) {
    const size_t end = std::min(rest.find_first_of(" \t"), rest.size());
    const std::string_view word = rest.substr(0, end);
    rest = trim(rest.substr(end));
    return word;
}

// What the game can use as written (Feedback.cpp spawn, Particle.hlsl, render::particleSoftFlags). Speed, gravity, drag and spin may be
// anything: below 0 they turn around
struct Range {
    std::string_view key;
    float lo, hi;
};
constexpr float kNoLimit = std::numeric_limits<float>::infinity();
constexpr Range kRanges[] = {
    {"count", 1.0f, static_cast<float>(kMaxParticles)}, {"lifetime", 0.01f, kNoLimit}, {"lifetimeRandom", 0.0f, 1.0f}, {"radius", 0.0f, kNoLimit},
    {"spread", 0.0f, 1.0f}, {"speedRandom", 0.0f, 1.0f}, {"sizeStart", 0.0f, kNoLimit}, {"sizeEnd", 0.0f, kNoLimit}, {"sizeKeys", 0.0f, kNoLimit},
    {"softness", 0.0f, 1.0f}, {"softDepth", 0.0f, 65.5f},
};

// Why the game can't use this value as written, empty when it can. text: a value parseValue took
std::string rangeProblem(const Effect& effect, const Field& field, std::string_view text) {
    std::vector<float> values;
    switch (field.kind) {
    case Kind::UInt: { // from the text: the field holds only the low 32 bits of a bigger number
        unsigned long long x = 0;
        std::from_chars(text.data(), text.data() + text.size(), x);
        values.push_back(static_cast<float>(x));
        break;
    }
    case Kind::Float: values.push_back(*static_cast<const float*>(at(effect, field))); break;
    case Kind::Vec3: {
        const Vec3 v = *static_cast<const Vec3*>(at(effect, field));
        values = {v.x, v.y, v.z};
        break;
    }
    case Kind::SizeKeys:
        for (const SizeKey& key : *static_cast<const std::vector<SizeKey>*>(at(effect, field))) values.push_back(key.size);
        break;
    case Kind::Color:
    case Kind::Bool:
    case Kind::ColorKeys: return {};
    }
    const std::string shown = std::string(field.key) + " " + std::string(text);
    if (std::any_of(values.begin(), values.end(), [](float v) { return !std::isfinite(v); })) return shown + " is not a finite number";
    for (const Range& r : kRanges) {
        if (r.key != field.key || std::all_of(values.begin(), values.end(), [&](float v) { return v >= r.lo && v <= r.hi; })) continue;
        std::string range;
        writeFloats(range, &r.lo, 1);
        if (r.hi == kNoLimit) return shown + " is out of range (" + range + " or more)";
        range += " to ";
        if (field.kind == Kind::UInt) range += std::to_string(static_cast<uint32_t>(r.hi));
        else writeFloats(range, &r.hi, 1);
        return shown + " is out of range (" + range + ")";
    }
    return {};
}

} // namespace

const std::vector<Field>& fields() {
    // Same order, keys and defaults as module-feedback Feedback.h MEALKIT_STRUCT(Effect)
    static const std::vector<Field> list = {
        MKFX_FIELD(count, UInt, "Count", "Particles at full strength", "Emission", 1, 512, true),
        MKFX_FIELD(lifetime, Float, "Lifetime", "Lifetime (s)", "Emission", 0.02f, 5.0f, true),
        MKFX_FIELD(lifetimeRandom, Float, "Lifetime random", "Lifetime random part (0 to 1)", "Emission", 0, 1, false),
        MKFX_FIELD(radius, Float, "Radius", "Start inside this sphere (m)", "Emission", 0, 5, false),
        MKFX_FIELD(direction, Vec3, "Direction", "Main direction", "Emission", -1, 1, false),
        MKFX_FIELD(spread, Float, "Spread", "Spread (0 straight, 1 every way)", "Emission", 0, 1, false),
        MKFX_FIELD(speed, Float, "Speed", "Speed (m/s)", "Motion", 0, 30, false),
        MKFX_FIELD(speedRandom, Float, "Speed random", "Speed random part (0 to 1)", "Motion", 0, 1, false),
        MKFX_FIELD(gravity, Float, "Gravity", "Gravity (m/s2, down)", "Motion", -20, 30, false),
        MKFX_FIELD(drag, Float, "Drag", "Drag (1/s)", "Motion", 0, 10, false),
        MKFX_FIELD(sizeStart, Float, "Size at start", "Size at start (m)", "Look", 0, 3, false),
        MKFX_FIELD(sizeEnd, Float, "Size at end", "Size at end (m)", "Look", 0, 3, false),
        MKFX_FIELD(sizeKeys, SizeKeys, "Size keys", "Sizes in between: share of life and size (m), like 0.2 0.6 0.5 0.3 (empty is straight)", "Look", 0, 3, false),
        MKFX_FIELD(colorStart, Color, "Color at start", "Color at start", "Look", 0, 1, false),
        MKFX_FIELD(colorEnd, Color, "Color at end", "Color at end", "Look", 0, 1, false),
        MKFX_FIELD(colorKeys, ColorKeys, "Color keys", "Colors in between: share of life and color, like 0.2 #FFFFFF 0.6 #FF8800 (empty is straight)", "Look", 0, 1, false),
        MKFX_FIELD(softness, Float, "Softness", "Edge softness (0 to 1)", "Look", 0, 1, false),
        MKFX_FIELD(softDepth, Float, "Soft depth", "Soft depth fade (m, 0: hard where it meets a surface)", "Look", 0, 2, false),
        MKFX_FIELD(spin, Float, "Spin", "Spin (turns per second, random sign)", "Look", 0, 5, false),
        MKFX_FIELD(additive, Bool, "Additive", "Additive (glow)", "Look", 0, 1, false),
    };
    return list;
}

const Field* findField(std::string_view key) {
    for (const Field& f : fields())
        if (key == f.key) return &f;
    return nullptr;
}

std::string formatValue(const Effect& effect, const Field& field) {
    const void* p = at(effect, field);
    std::string out;
    switch (field.kind) {
    case Kind::UInt: out = std::to_string(*static_cast<const uint32_t*>(p)); break;
    case Kind::Float: writeFloats(out, static_cast<const float*>(p), 1); break;
    case Kind::Vec3: writeFloats(out, &static_cast<const Vec3*>(p)->x, 3); break;
    case Kind::Bool: out = *static_cast<const bool*>(p) ? "true" : "false"; break;
    case Kind::Color: {
        out = colorText(*static_cast<const Color*>(p));
        break;
    }
    case Kind::SizeKeys:
        for (const SizeKey& key : *static_cast<const std::vector<SizeKey>*>(p)) {
            if (!out.empty()) out += ' ';
            const float v[2] = {key.at, key.size};
            writeFloats(out, v, 2);
        }
        break;
    case Kind::ColorKeys:
        for (const ColorKey& key : *static_cast<const std::vector<ColorKey>*>(p)) {
            if (!out.empty()) out += ' ';
            writeFloats(out, &key.at, 1);
            out += " " + colorText(key.color);
        }
        break;
    }
    return out;
}

bool parseValue(Effect& effect, const Field& field, std::string_view text) {
    void* p = at(effect, field);
    switch (field.kind) {
    case Kind::UInt: {
        unsigned long long x = 0;
        const std::from_chars_result r = std::from_chars(text.data(), text.data() + text.size(), x);
        if (r.ec != std::errc{} || r.ptr != text.data() + text.size()) return false;
        *static_cast<uint32_t*>(p) = static_cast<uint32_t>(x);
        return true;
    }
    case Kind::Float: return parseFloats(text, static_cast<float*>(p), 1);
    case Kind::Vec3: {
        float v[3];
        if (!parseFloats(text, v, 3)) return false;
        *static_cast<Vec3*>(p) = Vec3{v[0], v[1], v[2]};
        return true;
    }
    case Kind::Bool:
        if (text == "true" || text == "1") *static_cast<bool*>(p) = true;
        else if (text == "false" || text == "0") *static_cast<bool*>(p) = false;
        else return false;
        return true;
    case Kind::Color: {
        return parseColor(text, *static_cast<Color*>(p));
    }
    case Kind::SizeKeys: {
        std::vector<SizeKey> keys;
        for (std::string_view rest = trim(text); !rest.empty();) {
            SizeKey key;
            if (!parseFloats(nextWord(rest), &key.at, 1) || !(key.at > (keys.empty() ? 0.0f : keys.back().at) && key.at < 1.0f) ||
                !parseFloats(nextWord(rest), &key.size, 1))
                return false;
            keys.push_back(key);
        }
        *static_cast<std::vector<SizeKey>*>(p) = std::move(keys);
        return true;
    }
    case Kind::ColorKeys: {
        std::vector<ColorKey> keys;
        for (std::string_view rest = trim(text); !rest.empty();) {
            ColorKey key;
            if (!parseFloats(nextWord(rest), &key.at, 1) || !(key.at > (keys.empty() ? 0.0f : keys.back().at) && key.at < 1.0f) ||
                !parseColor(nextWord(rest), key.color))
                return false;
            keys.push_back(key);
        }
        *static_cast<std::vector<ColorKey>*>(p) = std::move(keys);
        return true;
    }
    }
    return false;
}

bool parse(std::string_view text, Effect& effect, std::vector<Problem>* problems, std::vector<Problem>* outOfRange) {
    const auto report = [&](int line, std::string message) {
        if (problems) problems->push_back({line, std::move(message)});
    };
    size_t start = 0;
    int lineNo = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string_view::npos) end = text.size();
        const std::string_view line = trim(text.substr(start, end - start));
        start = end + 1;
        ++lineNo;
        if (line.empty() || line[0] == '#') continue;
        if (line[0] == '@') { // "@format effect 1" (core/TextFormat.h readFormatLine)
            const std::string_view rest = trim(line.substr(1));
            if (rest.substr(0, 7) != "format ") {
                report(lineNo, "unknown line '" + std::string(line) + "'");
                continue;
            }
            const std::string_view value = trim(rest.substr(7));
            const size_t space = value.find(' ');
            const std::string_view kind = value.substr(0, space);
            if (kind != kFormatKind) {
                report(lineNo, "this is a '" + std::string(kind) + "' file, not an effect");
                return false;
            }
            const unsigned long version = space == std::string_view::npos ? 1 : std::strtoul(std::string(value.substr(space + 1)).c_str(), nullptr, 10);
            if (version > kFormatVersion) report(lineNo, "format version " + std::to_string(version) + " is newer than this tool reads; only known keys are read");
            continue;
        }
        const size_t space = line.find(' ');
        const std::string_view key = line.substr(0, space);
        const std::string_view value = space == std::string_view::npos ? std::string_view() : trim(line.substr(space + 1));
        const Field* field = findField(key);
        if (!field) {
            report(lineNo, "unknown field '" + std::string(key) + "' (line ignored)");
            continue;
        }
        if (!parseValue(effect, *field, value)) report(lineNo, "bad value '" + std::string(value) + "' for " + field->key + " (line ignored)");
        else if (outOfRange)
            if (std::string why = rangeProblem(effect, *field, value); !why.empty()) outOfRange->push_back({lineNo, std::move(why)});
    }
    return true;
}

std::string write(const Effect& effect) {
    std::string out = std::string("# ") + kHeader + "\n@format " + kFormatKind + " " + std::to_string(kFormatVersion) + "\n";
    for (const Field& f : fields()) out += std::string(f.key) + " " + formatValue(effect, f) + "\n";
    return out;
}

bool validName(std::string_view name) {
    if (name.empty() || name.size() > 64) return false;
    for (const char c : name)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    return true;
}

namespace {

// Calls use(offset of the name) for each `effect <name>` line
template <class F>
void eachUse(std::string_view feedback, std::string_view name, F&& use) {
    constexpr std::string_view kSpace = " \t\r", kKey = "effect";
    for (size_t start = 0; start < feedback.size();) {
        const size_t end = std::min(feedback.find('\n', start), feedback.size());
        const std::string_view line = feedback.substr(start, end - start);
        const size_t key = std::min(line.find_first_not_of(kSpace), line.size()), after = key + kKey.size();
        if (line.substr(key, kKey.size()) == kKey && after < line.size() && kSpace.find(line[after]) != std::string_view::npos) {
            const size_t value = line.find_first_not_of(kSpace, after);
            if (value != std::string_view::npos && line.substr(value, line.find_last_not_of(kSpace) - value + 1) == name) use(start + value);
        }
        start = end + 1;
    }
}

} // namespace

int countUses(std::string_view feedback, std::string_view name) {
    int uses = 0;
    eachUse(feedback, name, [&](size_t) { ++uses; });
    return uses;
}

int renameUses(std::string& feedback, std::string_view from, std::string_view to) {
    std::vector<size_t> places;
    eachUse(feedback, from, [&](size_t at) { places.push_back(at); });
    for (auto it = places.rbegin(); it != places.rend(); ++it) feedback.replace(*it, from.size(), to); // from the end: the places before stay right
    return static_cast<int>(places.size());
}

} // namespace mkfx

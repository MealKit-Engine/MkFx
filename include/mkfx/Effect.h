#pragma once

// One particle effect = assets/effects/<name>.fx (engine module-feedback `feedback::Effect`, `@format effect 1`,
// engine docs/DECISIONS.md 2026-10-27 "Particles use our own runtime"). This is the same struct without the engine: the
// fields, their order, defaults and text form are the engine's, so a file MkFx writes is the file the editor would write.
// When the engine adds a field, add it here in the same place (kFields) and bump nothing else: readers skip unknown keys.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace mkfx {

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    bool operator==(const Vec3&) const = default;
};

// RGBA8 packed like the engine's Color: r in the low byte, a in the high byte
struct Color {
    uint32_t value = 0xFFFFFFFFu;
    static constexpr Color rgb(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
        return {static_cast<uint32_t>(r) | (static_cast<uint32_t>(g) << 8) | (static_cast<uint32_t>(b) << 16) | (static_cast<uint32_t>(a) << 24)};
    }
    uint8_t r() const { return static_cast<uint8_t>(value); }
    uint8_t g() const { return static_cast<uint8_t>(value >> 8); }
    uint8_t b() const { return static_cast<uint8_t>(value >> 16); }
    uint8_t a() const { return static_cast<uint8_t>(value >> 24); }
    bool operator==(const Color&) const = default;
};

// A point the size or color goes through between start and end: its place is a share of the life, above 0 and below 1, in order
struct SizeKey {
    float at = 0.0f, size = 0.0f;
    bool operator==(const SizeKey&) const = default;
};
struct ColorKey {
    float at = 0.0f;
    Color color;
    bool operator==(const ColorKey&) const = default;
};

struct Effect {
    uint32_t count = 24;
    float lifetime = 0.6f;
    float lifetimeRandom = 0.3f;
    float radius = 0.1f;
    Vec3 direction{0.0f, 1.0f, 0.0f};
    float spread = 0.6f;
    float speed = 4.0f;
    float speedRandom = 0.5f;
    float gravity = 6.0f;
    float drag = 2.0f;
    float sizeStart = 0.25f;
    float sizeEnd = 0.05f;
    std::vector<SizeKey> sizeKeys; // the engine keeps the text and reads it at load; the file is the same
    Color colorStart = Color::rgb(255, 220, 140);
    Color colorEnd = Color::rgb(255, 80, 20, 0);
    std::vector<ColorKey> colorKeys;
    float softness = 0.6f;
    float softDepth = 0.0f; // not in the preview: it has no surfaces
    float spin = 0.0f;
    bool additive = true;

    bool operator==(const Effect&) const = default;
};

enum class Kind { UInt, Float, Vec3, Color, Bool, SizeKeys, ColorKeys };

// One field: the key in the file, the engine's description (English, the inspector's tooltip goes through tr()), the
// inspector group, and the slider range (values outside it are still kept: the file is the truth)
struct Field {
    const char* key;
    Kind kind;
    const char* label;   // English, short (tr() in the tool)
    const char* tooltip; // English: the engine's MEALKIT_FIELD description
    const char* group;   // "Emission", "Motion", "Look"
    float lo, hi;
    bool logarithmic;
    size_t offset;
};

const std::vector<Field>& fields();
inline void* at(Effect& e, const Field& f) { return reinterpret_cast<char*>(&e) + f.offset; }
inline const void* at(const Effect& e, const Field& f) { return reinterpret_cast<const char*>(&e) + f.offset; }

inline constexpr const char* kFormatKind = "effect";
inline constexpr uint32_t kFormatVersion = 1;
inline constexpr const char* kFolder = "effects"; // relative to <project>/assets, files are <name>.fx
inline constexpr const char* kExtension = ".fx";
inline constexpr const char* kHeader = "MealKit particle effect. Edit it in MkFx or the editor's [Feedback] panel.";

struct Problem {
    int line = 0;
    std::string message;
};

// Reads .fx text into effect (starting from the defaults the caller passed). Lines the engine would ignore (unknown keys,
// bad values, a newer format version) are reported and skipped, like the engine's loadTextFile. False only when the text
// isn't an effect at all (another @format kind)
// outOfRange: values that are read but that the game can't use as written: it clamps or caps them, or they can't be drawn.
// Not the sliders' ranges, which are only what the inspector offers
bool parse(std::string_view text, Effect& effect, std::vector<Problem>* problems = nullptr, std::vector<Problem>* outOfRange = nullptr);
// The file text: header comment, format line, then every field in order (the engine's saveTextFile)
std::string write(const Effect& effect);

// Text of one value, the engine's form: shortest floats that read back, colors #RRGGBB or #RRGGBBAA, true/false
std::string formatValue(const Effect& effect, const Field& field);
bool parseValue(Effect& effect, const Field& field, std::string_view text);
const Field* findField(std::string_view key);

// "<name>.fx" names in <project>/assets/effects that a name may use (letters, digits, _ and -, like the engine's pick list)
bool validName(std::string_view name);

// How many `effect <name>` lines a .feedback file has for this effect (assets/*.feedback): what a rename or a delete leaves behind
int countUses(std::string_view feedback, std::string_view name);
// The same lines with the effect's new name; every other byte of the file stays. Returns how many lines changed
int renameUses(std::string& feedback, std::string_view from, std::string_view to);

} // namespace mkfx

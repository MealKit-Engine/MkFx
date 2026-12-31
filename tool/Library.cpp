#include "Library.h"

#include "Strings.h"

#include <mkcontract/Files.h>

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace mkfx::tool {
namespace {

constexpr uint32_t kSize = 128; // pixels of a picture, and of a flipbook's cell
constexpr float kPi = 3.14159265f;

float saturate(float v) { return std::clamp(v, 0.0f, 1.0f); }
float smooth(float a, float b, float v) {
    const float t = saturate((v - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}

// Value noise, 0..1, the same on every computer (only integer hashing and float arithmetic)
float lattice(int x, int y, uint32_t seed) {
    uint32_t h = static_cast<uint32_t>(x) * 0x8DA6B343u ^ static_cast<uint32_t>(y) * 0xD8163841u ^ seed * 0xCB1AB31Fu;
    h = (h ^ (h >> 16)) * 0x85EBCA6Bu;
    h ^= h >> 13;
    return static_cast<float>(h >> 8) * (1.0f / 16777216.0f);
}
float noise(float x, float y, uint32_t seed) {
    const float fx = std::floor(x), fy = std::floor(y);
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
    const float tx = smooth(0, 1, x - fx), ty = smooth(0, 1, y - fy);
    const float a = lattice(ix, iy, seed) + (lattice(ix + 1, iy, seed) - lattice(ix, iy, seed)) * tx;
    const float b = lattice(ix, iy + 1, seed) + (lattice(ix + 1, iy + 1, seed) - lattice(ix, iy + 1, seed)) * tx;
    return a + (b - a) * ty;
}
float fbm(float x, float y, uint32_t seed) {
    return noise(x, y, seed) * 0.55f + noise(x * 2.1f, y * 2.1f, seed + 1) * 0.3f + noise(x * 4.3f, y * 4.3f, seed + 2) * 0.15f;
}

// x, y: -1..1, y up. The alpha of one point, 0..1. t: the moment of a flipbook, 0..1
float shape(std::string_view id, float x, float y, float t) {
    const float r = std::hypot(x, y), angle = std::atan2(y, x), edge = 1.0f - smooth(0.92f, 1.0f, r); // nothing touches the border
    if (id == "soft") return saturate(std::exp(-r * r * 4.5f) - std::exp(-4.5f)) * 1.02f;
    if (id == "glow") return saturate(std::exp(-r * r * 40.0f) + 0.45f * std::exp(-r * r * 4.0f)) * edge;
    if (id == "disc") return 1.0f - smooth(0.82f, 0.9f, r);
    if (id == "ring") return saturate(std::exp(-std::pow((r - 0.75f) / 0.07f, 2.0f))) * edge;
    if (id == "spark") return saturate(std::exp(-x * x * 90.0f) * (1.0f - smooth(0.2f, 0.95f, std::fabs(y))) + std::exp(-(x * x * 60.0f + y * y * 14.0f))) * edge;
    if (id == "star") {
        const float arm = std::exp(-std::fabs(x) * 26.0f) * std::exp(-y * y * 3.0f) + std::exp(-std::fabs(y) * 26.0f) * std::exp(-x * x * 3.0f);
        return saturate(arm + std::exp(-r * r * 30.0f)) * edge;
    }
    if (id == "flare") {
        const float rays = std::pow(std::fabs(std::cos(angle * 3.0f)), 24.0f) * std::exp(-r * r * 3.0f) * 0.8f;
        return saturate(rays + std::exp(-r * r * 24.0f) + 0.2f * std::exp(-r * r * 4.0f)) * edge;
    }
    if (id == "smoke") return saturate((1.0f - smooth(0.25f, 0.95f, r + (fbm(x * 2.2f, y * 2.2f, 7) - 0.5f) * 0.6f)) * (0.55f + 0.75f * fbm(x * 3.5f + 9, y * 3.5f, 11))) * edge;
    if (id == "shard") {
        // A lopsided triangle
        const float a = y - 0.85f + std::fabs(x) * 0.2f + x * 1.7f, b = y - 0.85f + std::fabs(x) * 0.2f - x * 2.4f, c = -0.6f - y + x * 0.25f;
        return 1.0f - smooth(-0.04f, 0.04f, std::max({a * 0.5f, b * 0.4f, c}));
    }
    if (id == "leaf") {
        const float half = 0.45f * (1.0f - y * y / 0.81f);
        const float body = 1.0f - smooth(-0.04f, 0.04f, std::fabs(x) - half);
        return std::fabs(y) > 0.9f ? 0.0f : body * (std::fabs(x) < 0.025f ? 0.6f : 1.0f);
    }
    if (id == "snow") {
        float a = std::fmod(angle + 4.0f * kPi, kPi / 3.0f) - kPi / 6.0f; // six alike arms
        const float u = r * std::cos(a), v = std::fabs(r * std::sin(a));
        const float arm = (1.0f - smooth(0.03f, 0.08f, v)) * (1.0f - smooth(0.82f, 0.9f, u));
        const float branch = (1.0f - smooth(0.02f, 0.07f, std::fabs(v - (u - 0.45f) * 0.8f))) * smooth(0.4f, 0.47f, u) * (1.0f - smooth(0.66f, 0.72f, u));
        return saturate(arm + branch + std::exp(-r * r * 50.0f));
    }
    if (id == "drop") {
        const float ball = std::hypot(x, y + 0.35f) - 0.45f;
        const float tail = y > -0.35f && y < 0.85f ? std::fabs(x) - 0.45f * std::pow(1.0f - (y + 0.35f) / 1.2f, 1.4f) : 1.0f;
        return 1.0f - smooth(-0.04f, 0.04f, std::min(ball, tail));
    }
    if (id == "square") return 1.0f - smooth(0.6f, 0.66f, std::max(std::fabs(x), std::fabs(y)));
    if (id == "flame") {
        // Round below, a flickering tip above
        const float sway = (fbm(x * 2.0f, y * 2.0f - t * 6.0f, 23) - 0.5f) * 0.55f * saturate(y + 0.8f);
        const float wide = y < -0.3f ? std::sqrt(std::max(0.0f, 1.0f - std::pow((y + 0.3f) / 0.6f, 2.0f))) * 0.55f : 0.55f * std::pow(saturate(1.0f - (y + 0.3f) / 1.2f), 0.9f);
        const float d = std::fabs(x + sway) / std::max(wide, 0.001f);
        return saturate((1.0f - smooth(0.35f, 1.05f, d)) * (0.6f + 0.7f * fbm(x * 3.0f, y * 3.0f - t * 9.0f, 29))) * edge;
    }
    if (id == "smoke_sheet") {
        // A puff that opens and tears apart
        const float grown = 0.45f + 0.5f * std::sqrt(t);
        const float n = fbm(x * 2.5f / grown, y * 2.5f / grown - t * 0.8f, 31);
        const float body = 1.0f - smooth(grown * 0.35f, grown, r + (n - 0.5f) * 0.7f);
        const float holes = smooth(t * 0.75f - 0.1f, t * 0.75f + 0.25f, fbm(x * 4.0f, y * 4.0f, 37));
        return saturate(body * holes * (0.6f + 0.6f * n)) * (1.0f - smooth(0.75f, 1.0f, t) * 0.8f) * edge;
    }
    if (id == "fire_sheet") {
        // A ball of fire that rises and breaks up
        const float grown = 0.55f + 0.4f * std::sqrt(t);
        const float n = fbm(x * 3.0f, y * 3.0f - t * 4.0f, 41);
        const float body = 1.0f - smooth(grown * 0.3f, grown, std::hypot(x, y - t * 0.15f) + (n - 0.5f) * 0.9f);
        const float eaten = smooth(t * 0.8f - 0.15f, t * 0.8f + 0.2f, n);
        return saturate(body * eaten * 1.3f) * edge;
    }
    return 0.0f;
}

} // namespace

const std::vector<LibraryPicture>& libraryPictures() {
    static const std::vector<LibraryPicture> list = {
        {"soft", trn("Soft dot")},   {"glow", trn("Glow")},        {"disc", trn("Disc")},      {"ring", trn("Ring picture")},
        {"spark", trn("Spark")},     {"star", trn("Star")},        {"flare", trn("Flare")},    {"smoke", trn("Smoke puff")},
        {"flame", trn("Flame")},     {"shard", trn("Shard")},      {"leaf", trn("Leaf")},      {"snow", trn("Snowflake")},
        {"drop", trn("Drop")},       {"square", trn("Square")},    {"smoke_sheet", trn("Smoke flipbook"), 4, 4},
        {"fire_sheet", trn("Fire flipbook"), 4, 4},
    };
    return list;
}

std::string libraryFile(std::string_view id) { return std::string(kLibraryFolder) + std::string(id) + ".png"; }

const LibraryPicture* libraryPictureOf(std::string_view file) {
    for (const LibraryPicture& p : libraryPictures())
        if (file == libraryFile(p.id)) return &p;
    return nullptr;
}

Image drawLibraryPicture(std::string_view id) {
    const LibraryPicture* picture = nullptr;
    for (const LibraryPicture& p : libraryPictures())
        if (id == p.id) picture = &p;
    if (!picture) return {};
    const uint32_t cells = picture->columns * picture->rows;
    Image out{kSize * picture->columns, kSize * picture->rows, {}};
    out.rgba.assign(static_cast<size_t>(out.width) * out.height * 4, 255);
    for (uint32_t c = 0; c < cells; ++c) {
        const float t = cells > 1 ? static_cast<float>(c) / static_cast<float>(cells - 1) : 0.0f;
        for (uint32_t y = 0; y < kSize; ++y)
            for (uint32_t x = 0; x < kSize; ++x) {
                const float px = (static_cast<float>(x) + 0.5f) / kSize * 2.0f - 1.0f, py = 1.0f - (static_cast<float>(y) + 0.5f) / kSize * 2.0f;
                const size_t at = (static_cast<size_t>((c / picture->columns) * kSize + y) * out.width + (c % picture->columns) * kSize + x) * 4;
                out.rgba[at + 3] = static_cast<uint8_t>(saturate(shape(id, px, py, t)) * 255.0f + 0.5f);
            }
    }
    return out;
}

bool addLibraryPictures(const std::string& project, const Effect& effect, std::vector<std::string>& written, std::string& error) {
    for (const UsedFile& used : usedFiles(effect)) {
        const LibraryPicture* picture = libraryPictureOf(used.file);
        if (!picture) continue;
        const std::string path = mkcontract::joinPath(project, "assets/" + used.file);
        if (mkcontract::pathExists(path)) continue;
        std::error_code ec;
        std::filesystem::create_directories(mkcontract::pathOf(path).parent_path(), ec);
        if (!saveImage(path, drawLibraryPicture(picture->id))) {
            error = path;
            return false;
        }
        written.push_back(used.file);
    }
    return true;
}

} // namespace mkfx::tool

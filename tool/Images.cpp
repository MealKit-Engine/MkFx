#include "Images.h"

#include <mkcontract/Files.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <iterator>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_TGA
#define STBI_ONLY_BMP
#define STBI_NO_STDIO
#include <stb_image.h>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace mkfx::tool {
namespace {

const std::array<float, 256>& linearOf() {
    static const std::array<float, 256> table = [] {
        std::array<float, 256> t{};
        for (size_t i = 0; i < t.size(); ++i) {
            const float s = static_cast<float>(i) / 255.0f;
            t[i] = s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f);
        }
        return t;
    }();
    return table;
}

uint8_t byteOf(float linear) {
    const float v = std::clamp(linear, 0.0f, 1.0f);
    return static_cast<uint8_t>((v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f) * 255.0f + 0.5f);
}

// Another size: every new pixel is the average of the old ones it covers (or the one it lies in, when it grows), weighted by alpha
Image scaled(const Image& in, uint32_t width, uint32_t height) {
    if (in.width == width && in.height == height) return in;
    const auto& linear = linearOf();
    Image out{width, height, std::vector<uint8_t>(static_cast<size_t>(width) * height * 4)};
    for (uint32_t y = 0; y < height; ++y)
        for (uint32_t x = 0; x < width; ++x) {
            const uint32_t x0 = static_cast<uint32_t>(uint64_t(x) * in.width / width), x1 = std::max(static_cast<uint32_t>(uint64_t(x + 1) * in.width / width), x0 + 1);
            const uint32_t y0 = static_cast<uint32_t>(uint64_t(y) * in.height / height), y1 = std::max(static_cast<uint32_t>(uint64_t(y + 1) * in.height / height), y0 + 1);
            float sum[3] = {}, alpha = 0.0f;
            for (uint32_t sy = y0; sy < y1; ++sy)
                for (uint32_t sx = x0; sx < x1; ++sx) {
                    const uint8_t* p = &in.rgba[(static_cast<size_t>(sy) * in.width + sx) * 4];
                    const float a = p[3] / 255.0f;
                    for (int c = 0; c < 3; ++c) sum[c] += linear[p[c]] * a;
                    alpha += a;
                }
            uint8_t* to = &out.rgba[(static_cast<size_t>(y) * width + x) * 4];
            for (int c = 0; c < 3; ++c) to[c] = alpha > 0.0f ? byteOf(sum[c] / alpha) : 0;
            to[3] = static_cast<uint8_t>(alpha / static_cast<float>((x1 - x0) * (y1 - y0)) * 255.0f + 0.5f);
        }
    return out;
}

void clearBlack(Image& image) {
    for (size_t i = 0; i + 3 < image.rgba.size(); i += 4) {
        uint8_t* p = &image.rgba[i];
        const int most = std::max({p[0], p[1], p[2]});
        for (int c = 0; c < 3 && most; ++c) p[c] = static_cast<uint8_t>(p[c] * 255 / most);
        p[3] = static_cast<uint8_t>(p[3] * most / 255);
    }
}

// "smoke_2" before "smoke_10"
bool naturalLess(const std::string& a, const std::string& b) {
    size_t i = 0, k = 0;
    const auto digit = [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; };
    while (i < a.size() && k < b.size()) {
        if (digit(a[i]) && digit(b[k])) {
            size_t ie = i, ke = k;
            while (ie < a.size() && digit(a[ie])) ++ie;
            while (ke < b.size() && digit(b[ke])) ++ke;
            std::string x = a.substr(i, ie - i), y = b.substr(k, ke - k);
            x.erase(0, std::min(x.find_first_not_of('0'), x.size() - 1)), y.erase(0, std::min(y.find_first_not_of('0'), y.size() - 1));
            if (x.size() != y.size()) return x.size() < y.size();
            if (x != y) return x < y;
            i = ie, k = ke;
            continue;
        }
        if (a[i] != b[k]) return a[i] < b[k];
        ++i, ++k;
    }
    return a.size() - i < b.size() - k;
}

} // namespace

bool decodeImage(const void* data, size_t size, Image& out) {
    int w = 0, h = 0, channels = 0;
    stbi_uc* pixels = stbi_load_from_memory(static_cast<const stbi_uc*>(data), static_cast<int>(size), &w, &h, &channels, 4);
    if (!pixels) return false;
    out.width = static_cast<uint32_t>(w), out.height = static_cast<uint32_t>(h);
    out.rgba.assign(pixels, pixels + static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
    stbi_image_free(pixels);
    return true;
}

bool loadImage(const std::string& path, Image& out, std::string& error) {
    out = {};
    std::string bytes;
    if (!mkcontract::readFile(path, bytes)) {
        error = "cannot read " + path;
        return false;
    }
    int w = 0, h = 0, channels = 0;
    if (!stbi_info_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()), static_cast<int>(bytes.size()), &w, &h, &channels)) {
        error = path + ": not a picture that can be read (PNG, JPEG, TGA, BMP)";
        return false;
    }
    if (w > static_cast<int>(kMaxPicture) || h > static_cast<int>(kMaxPicture)) {
        error = path + ": " + std::to_string(w) + " x " + std::to_string(h) + " pixels, at most " + std::to_string(kMaxPicture) + " on a side";
        return false;
    }
    if (decodeImage(bytes.data(), bytes.size(), out)) return true;
    error = path + ": " + stbi_failure_reason();
    return false;
}

bool saveImage(const std::string& path, const Image& image) {
    if (image.empty()) return false;
    std::string bytes;
    const auto write = [](void* to, void* data, int size) { static_cast<std::string*>(to)->append(static_cast<const char*>(data), static_cast<size_t>(size)); };
    if (!stbi_write_png_to_func(write, &bytes, static_cast<int>(image.width), static_cast<int>(image.height), 4, image.rgba.data(), static_cast<int>(image.width * 4))) return false;
    std::error_code ec;
    if (const auto folder = mkcontract::pathOf(path).parent_path(); !folder.empty()) std::filesystem::create_directories(folder, ec);
    return mkcontract::writeFile(path, bytes);
}

std::vector<uint8_t> textureOf(const Image& image, uint32_t& levels) {
    const auto& linear = linearOf();
    uint32_t w = image.width, h = image.height;
    std::vector<uint8_t> out;
    out.reserve(image.rgba.size() * 3 / 2);
    std::vector<float> level(image.rgba.size()), next;
    for (size_t i = 0; i + 3 < level.size(); i += 4) {
        level[i + 3] = image.rgba[i + 3] / 255.0f;
        for (size_t c = 0; c < 3; ++c) level[i + c] = linear[image.rgba[i + c]] * level[i + 3];
    }
    for (levels = 1;; ++levels) {
        for (size_t i = 0; i + 3 < level.size(); i += 4) {
            for (size_t c = 0; c < 3; ++c) out.push_back(byteOf(level[i + c]));
            out.push_back(static_cast<uint8_t>(level[i + 3] * 255.0f + 0.5f));
        }
        if (w == 1 && h == 1) return out;
        const uint32_t nw = std::max(w / 2, 1u), nh = std::max(h / 2, 1u);
        next.assign(static_cast<size_t>(nw) * nh * 4, 0.0f);
        for (uint32_t y = 0; y < nh; ++y)
            for (uint32_t x = 0; x < nw; ++x)
                for (uint32_t k = 0; k < 4; ++k) {
                    const size_t from = (static_cast<size_t>(std::min(y * 2 + k / 2, h - 1)) * w + std::min(x * 2 + k % 2, w - 1)) * 4;
                    for (size_t c = 0; c < 4; ++c) next[(static_cast<size_t>(y) * nw + x) * 4 + c] += level[from + c] * 0.25f;
                }
        level.swap(next);
        w = nw, h = nh;
    }
}

bool packFlipbook(const std::vector<Image>& frames, const PackOptions& options, Packed& out, std::string& error) {
    out = {};
    const uint32_t count = static_cast<uint32_t>(frames.size());
    if (!count || std::any_of(frames.begin(), frames.end(), [](const Image& f) { return f.empty(); })) {
        error = "no pictures";
        return false;
    }
    uint32_t cw = 1, ch = 1;
    for (const Image& f : frames) cw = std::max(cw, f.width), ch = std::max(ch, f.height);
    // As square a picture as it gets, not a square number of cells: tall cells get more columns
    uint32_t columns = options.columns ? std::min(options.columns, count)
                                       : std::clamp(static_cast<uint32_t>(std::ceil(std::sqrt(static_cast<double>(count) * ch / cw) - 1e-6)), 1u, count);
    if (!options.columns) // fewer empty cells when a neighbor fits them all
        for (const uint32_t c : {columns + 1, columns > 1 ? columns - 1 : columns})
            if (c <= count && count % columns != 0 && count % c == 0) columns = c;
    const uint32_t rows = (count + columns - 1) / columns;
    if (columns > 64 || rows > 64) { // Emitter::columns and rows
        error = std::to_string(count) + " pictures are too many: a flipbook has at most 64 columns and 64 rows";
        return false;
    }
    float shrink = options.cell ? static_cast<float>(options.cell) / static_cast<float>(std::max(cw, ch)) : 1.0f;
    shrink = std::min({shrink, static_cast<float>(kMaxPicture / columns) / static_cast<float>(cw), static_cast<float>(kMaxPicture / rows) / static_cast<float>(ch)});
    const auto size = [shrink](uint32_t v) { return std::max(static_cast<uint32_t>(static_cast<float>(v) * shrink + 0.5f), 1u); };
    cw = size(cw), ch = size(ch);
    out.columns = columns, out.rows = rows, out.cells = count;
    out.image = {cw * columns, ch * rows, std::vector<uint8_t>(static_cast<size_t>(cw) * columns * ch * rows * 4)};
    for (uint32_t i = 0; i < count; ++i) {
        Image f = scaled(frames[i], std::min(size(frames[i].width), cw), std::min(size(frames[i].height), ch));
        if (options.blackIsClear) clearBlack(f);
        const uint32_t x = i % columns * cw + (cw - f.width) / 2, y = i / columns * ch + (ch - f.height) / 2;
        for (uint32_t row = 0; row < f.height; ++row)
            std::copy_n(&f.rgba[static_cast<size_t>(row) * f.width * 4], f.width * 4, &out.image.rgba[(static_cast<size_t>(y + row) * out.image.width + x) * 4]);
    }
    return true;
}

bool packFiles(std::vector<std::string> files, const PackOptions& options, Packed& out, std::string& error) {
    std::sort(files.begin(), files.end(), naturalLess);
    std::vector<Image> frames(files.size());
    for (size_t i = 0; i < files.size(); ++i)
        if (!loadImage(files[i], frames[i], error)) return false;
    return packFlipbook(frames, options, out, error);
}

std::string pictureName(const std::vector<std::string>& files) {
    std::string name;
    if (!files.empty())
        for (const char c : mkcontract::utf8Of(mkcontract::pathOf(files[0]).stem()))
            name += std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' ? c : '_';
    if (files.size() > 1)
        while (!name.empty() && !std::isalpha(static_cast<unsigned char>(name.back()))) name.pop_back();
    return name.empty() ? "picture" : name.substr(0, 60);
}

void heatColor(float layers, uint8_t out[3]) {
    const Heat* to = kHeat;
    while (to + 1 != std::end(kHeat) && to->layers < layers) ++to;
    const Heat* from = to == kHeat ? to : to - 1;
    const float t = to == from ? 0.0f : std::clamp((layers - from->layers) / (to->layers - from->layers), 0.0f, 1.0f);
    for (int c = 0; c < 3; ++c) out[c] = static_cast<uint8_t>(static_cast<float>(from->color[c]) * (1.0f - t) + static_cast<float>(to->color[c]) * t + 0.5f);
}

} // namespace mkfx::tool

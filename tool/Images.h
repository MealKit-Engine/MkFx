#pragma once

// Pictures of effects: reading and writing files, and packing the frames of an animation into one picture (a flipbook). No window: the app, --pack and
// tests/EffectTests.cpp use it.
#include <cstdint>
#include <string>
#include <vector>

namespace mkfx::tool {

struct Image { // RGBA8, sRGB, straight alpha, from the top left
    uint32_t width = 0, height = 0;
    std::vector<uint8_t> rgba;
    bool empty() const { return rgba.empty(); }
    bool operator==(const Image&) const = default;
};

inline constexpr const char* kImageKinds[] = {".png", ".jpg", ".jpeg", ".tga", ".bmp"}; // what an import reads. The game reads PNG
inline constexpr uint32_t kMaxPicture = 8192;                                           // pixels on a side: more than some graphics cards take

bool decodeImage(const void* data, size_t size, Image& out); // a file that is in memory
bool loadImage(const std::string& path, Image& out, std::string& error);
bool saveImage(const std::string& path, const Image& image); // PNG
// For the graphics card: alpha multiplied in and all smaller sizes behind it, averaged in linear light (as the engine does)
std::vector<uint8_t> textureOf(const Image& image, uint32_t& levels);

struct PackOptions {
    uint32_t columns = 0;      // 0: as square as it gets
    uint32_t cell = 0;         // the longer side of a cell in pixels; 0: as big as the biggest frame, less when the whole would be too big
    bool blackIsClear = false; // frames drawn on black without alpha: the darker, the more transparent
};
struct Packed {
    Image image;
    uint32_t columns = 0, rows = 0, cells = 0;
};
// Frames row by row, each in the middle of its cell. False with the reason: none, or too many
bool packFlipbook(const std::vector<Image>& frames, const PackOptions& options, Packed& out, std::string& error);
// The same from files, in the order people expect (frame2 before frame10). One file: only converted
bool packFiles(std::vector<std::string> files, const PackOptions& options, Packed& out, std::string& error);

// What to call the picture made from such files: "flame_01.png", "flame_02.png" are "flame"
std::string pictureName(const std::vector<std::string>& files);

// The overdraw heat map: how often a pixel is drawn, as a color
struct Heat {
    float layers;
    uint8_t color[3];
};
inline constexpr Heat kHeat[] = {{0, {0, 0, 0}}, {1, {24, 40, 110}}, {4, {30, 120, 200}}, {8, {40, 180, 90}}, {16, {240, 210, 40}}, {32, {225, 50, 30}}, {50, {255, 255, 255}}};
void heatColor(float layers, uint8_t out[3]);

} // namespace mkfx::tool

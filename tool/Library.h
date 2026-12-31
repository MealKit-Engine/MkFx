#pragma once

// Particle pictures that come with MkFx, made by code (no files to ship): white with a shape in the alpha, so the particle's color tints them.
// A project gets one as assets/textures/mkfx/<id>.png when an effect takes it. No window: the app, --library and tests/EffectTests.cpp use it.
#include "Images.h"
#include "mkfx/Effect.h"

#include <string>
#include <string_view>
#include <vector>

namespace mkfx::tool {

struct LibraryPicture {
    const char* id;
    const char* name;           // screen text
    uint32_t columns = 1, rows = 1; // a flipbook's cells
};
const std::vector<LibraryPicture>& libraryPictures();

inline constexpr const char* kLibraryFolder = "textures/mkfx/"; // under assets/
std::string libraryFile(std::string_view id);                  // "textures/mkfx/<id>.png"
const LibraryPicture* libraryPictureOf(std::string_view file); // null: not one of them
Image drawLibraryPicture(std::string_view id);                 // empty: no such picture

// Writes the pictures of the library that the effect names and the project doesn't have. A file that is there stays as it is.
// written: the ones it made. False: one couldn't be written (error says which)
bool addLibraryPictures(const std::string& project, const Effect& effect, std::vector<std::string>& written, std::string& error);

} // namespace mkfx::tool

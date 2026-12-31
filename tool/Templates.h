#pragma once

// Finished effects to start from, beside the library's plain presets (mkfx/Presets.h). They use the pictures of Library.h, so they live in the
// tool: an effect made from one gets its pictures written into the project (addLibraryPictures).
#include "mkfx/Presets.h"

#include <vector>

namespace mkfx::tool {

// The text of each as a .fx file, for tests
struct TemplateText {
    const char* id;
    const char* name; // screen text
    const char* text;
};
const std::vector<TemplateText>& templateTexts();

// Everything New effect offers that comes with MkFx: the library's presets, then these
const std::vector<mkfx::Preset>& builtinPresets();

} // namespace mkfx::tool

#pragma once

// Pictures of a project's effects without a person: one of a moment (--picture), and golden pictures to notice when an effect looks different (--golden)
#include "GameView.h"

#include <string>

namespace mkfx::tool {

struct PictureJob {
    std::string project, effect; // effect empty: all of them (golden)
    std::string out;             // --picture: the PNG
    float at = 0.3f;             // seconds after its start
    uint32_t width = 960, height = 540;
    ViewSettings view;
};
inline constexpr const char* kGoldenFolder = "tests/effects"; // of a project: <effect>.png, three moments side by side

// All return the exit code. Without a graphics card a check says SKIP and passes, a picture fails
int takePicture(const PictureJob& job);
int checkPictures(const PictureJob& job, bool update);

} // namespace mkfx::tool

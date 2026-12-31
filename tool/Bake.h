#pragma once

// An effect drawn by the game's renderer into one flipbook picture with transparency, to use where the whole effect is too much (far away, many
// at once, another emitter's picture). No window of its own: the app and --bake.
#include "Pictures.h"

#include <string>

namespace mkfx::tool {

struct BakeJob {
    std::string project;
    Effect effect;
    uint32_t columns = 4, rows = 4, cell = 256; // cell: pixels of a square cell
};
struct Baked {
    Image image;
    float seconds = 0.0f; // of the effect that the cells cover
    float size = 0.0f;    // meters a cell is high and wide: a sprite of this size shows the effect as big as it is
};

// view: ready and set to the job's project. False with the reason: nothing to see, or the renderer gave no picture
bool bake(GameView& view, const BakeJob& job, Baked& out, std::string& error);
// --bake <out.png>: with a window of its own. Returns the exit code
int bakeToFile(const BakeJob& job, const std::string& out);

} // namespace mkfx::tool

#pragma once

// Editors of an effect's look over life: points on a line for the size, handles under a ramp for the color
#include "mkfx/Effect.h"

namespace mkfx::tool {

// point: the picked one, 0 the start value, then the keys, the last the end value; -1 none. True when the effect changed
bool sizeCurve(Effect& fx, int& point);
bool colorRamp(Effect& fx, int& point);
bool colorField(const char* id, Color& c); // MkKit's color edit on a Color

} // namespace mkfx::tool

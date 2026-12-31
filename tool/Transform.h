#pragma once

// Changes to a whole effect at once: how big it is, and how fast it plays. No window: the app, --resize and tests/EffectTests.cpp use it.
#include "mkfx/Effect.h"

namespace mkfx::tool {

// Every length, and what is measured in lengths, times `by`: the effect looks the same, only larger or smaller. by > 0.
// The distances of `reach` stay (they are about the camera), and so does what is a share of the screen (distortion)
void resize(Effect& effect, float by);

// The same effect played `by` times as fast (0.5: half as fast, twice as long). by > 0
void retime(Effect& effect, float by);

} // namespace mkfx::tool

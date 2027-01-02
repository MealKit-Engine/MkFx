#pragma once

// Editors of an emitter's values that are more than a number: curves and color ramps over a particle's life, the two sides of "a | b",
// and the menu that turns one kind into another and picks the parameter a value is multiplied by
#include "mkfx/Effect.h"

#include <string>

namespace mkfx::tool {

// The curve point in hand. of: which value it belongs to ("<emitter>.<field>"); point -1: none
struct Picked {
    std::string of;
    int side = 0; // 0: keys, 1: to
    int point = -1;
};

// The rows of one field, its name included. of: Picked::of of this field. True when the emitter changed
bool curveRows(Emitter& emitter, const Field& field, const std::string& of, Picked& picked, const Effect& effect, bool iconFont);
bool gradientRows(Emitter& emitter, const Field& field, const std::string& of, Picked& picked, const Effect& effect, bool iconFont);
bool numberRow(Emitter& emitter, const Field& field, const Effect& effect, bool iconFont); // Kind::UInt and Kind::Float
bool burstRows(Emitter& emitter, const Field& field, bool iconFont);
bool colliderRows(Emitter& emitter, const Field& field, bool iconFont); // Kind::Colliders
// The same graph and ramp for a value that isn't an emitter's: a node's own. x of a node graph, 0 to 1
bool freeCurve(Curve& curve, const std::string& of, Picked& picked);
bool freeGradient(Gradient& gradient, const std::string& of, Picked& picked);
bool colorField(const char* id, Color& c); // MkKit's color edit on a Color

} // namespace mkfx::tool

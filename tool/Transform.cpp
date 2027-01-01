#include "Transform.h"

#include <cmath>

namespace mkfx::tool {
namespace {

void scale(float& v, float by) { v *= by; }
void scale(Vec3& v, float by) { v.x *= by, v.y *= by, v.z *= by; }
void scale(Curve& curve, float by) {
    for (auto* keys : {&curve.keys, &curve.to})
        for (CurveKey& k : *keys) k.value *= by;
}

} // namespace

void resize(Effect& effect, float by) {
    if (!(by > 0.0f) || !std::isfinite(by)) return;
    for (Emitter& e : effect.emitters) {
        scale(e.radius, by), scale(e.shapeSize, by), scale(e.offset, by), scale(e.radial, by);
        scale(e.speed, by), scale(e.speedRange, by), scale(e.gravity, by), scale(e.wind, by);
        scale(e.vortex, by), scale(e.attract, by), scale(e.attractTo, by);
        scale(e.noise, by), scale(e.noiseSize, by);
        scale(e.floor, by);
        for (Collider& c : e.colliders) {
            scale(c.at, by);
            if (c.shape != Collider::Shape::Plane) scale(c.size, by); // a plane's is a direction
        }
        scale(e.beamTo, by), scale(e.beamNoise, by);
        scale(e.size, by), scale(e.softDepth, by), scale(e.lightRange, by), scale(e.pictureLength, by);
        scale(e.distance, 1.0f / by); // as many particles along a way that is longer
        // A mesh shape's points are the model's own: only its speed and particles change
    }
}

void retime(Effect& effect, float by) {
    if (!(by > 0.0f) || !std::isfinite(by)) return;
    const float over = 1.0f / by;
    for (Emitter& e : effect.emitters) {
        scale(e.delay, over), scale(e.duration, over), scale(e.lifetime, over), scale(e.prewarm, over);
        for (Burst& b : e.bursts) {
            scale(b.at, over), scale(b.every, over);
            if (b.every > 0.0f) b.every = std::max(b.every, kMinBurstEvery);
        }
        scale(e.rate, by), scale(e.speed, by), scale(e.wind, by), scale(e.drag, by), scale(e.spin, by), scale(e.fps, by), scale(e.noiseSpeed, by);
        scale(e.orbit, by), scale(e.radial, by), scale(e.speedRange, by);
        scale(e.gravity, by * by), scale(e.vortex, by * by), scale(e.attract, by * by), scale(e.noise, by * by);
        scale(e.stretch, over); // as long as before: the way of a shorter time at a higher speed
    }
}

} // namespace mkfx::tool

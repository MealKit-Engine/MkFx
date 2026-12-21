#include "mkfx/Presets.h"

namespace mkfx {

const std::vector<Preset>& presets() {
    static const std::vector<Preset> list = [] {
        const auto rgb = [](uint32_t hex, uint8_t a = 255) {
            return Color::rgb(static_cast<uint8_t>(hex >> 16), static_cast<uint8_t>(hex >> 8), static_cast<uint8_t>(hex), a);
        };
        std::vector<Preset> out;
        out.push_back({"effect", "Basic", {}});
        Effect fx;
        fx.count = 40, fx.lifetime = 0.45f, fx.lifetimeRandom = 0.6f, fx.radius = 0.05f, fx.spread = 0.8f, fx.speed = 8.0f, fx.speedRandom = 0.7f, fx.gravity = 12.0f;
        fx.drag = 1.0f, fx.sizeStart = 0.09f, fx.sizeEnd = 0.02f, fx.colorStart = rgb(0xFFF4C8), fx.colorEnd = rgb(0xFF5A14, 0), fx.softness = 0.4f;
        fx.colorKeys = {{0.4f, rgb(0xFFB040)}};
        out.push_back({"sparks", "Sparks", fx});

        fx = Effect{};
        fx.count = 60, fx.lifetime = 0.6f, fx.lifetimeRandom = 0.4f, fx.radius = 0.4f, fx.spread = 1.0f, fx.speed = 10.0f, fx.speedRandom = 0.6f, fx.gravity = 1.0f, fx.drag = 4.0f;
        fx.sizeStart = 0.3f, fx.sizeEnd = 0.2f, fx.colorStart = rgb(0xFFF0C0), fx.colorEnd = rgb(0x801808, 0), fx.softness = 0.8f, fx.spin = 0.2f;
        fx.sizeKeys = {{0.2f, 0.9f}}, fx.colorKeys = {{0.3f, rgb(0xFF9A30, 200)}};
        out.push_back({"explosion", "Explosion", fx});

        fx = Effect{};
        fx.count = 24, fx.lifetime = 2.2f, fx.lifetimeRandom = 0.4f, fx.radius = 0.2f, fx.spread = 0.35f, fx.speed = 1.6f, fx.speedRandom = 0.5f, fx.gravity = -0.6f, fx.drag = 0.8f;
        fx.sizeStart = 0.3f, fx.sizeEnd = 1.4f, fx.colorStart = rgb(0x8C9098, 0), fx.colorEnd = rgb(0x5A5E66, 0), fx.softness = 1.0f, fx.spin = 0.08f, fx.additive = false;
        fx.sizeKeys = {{0.3f, 0.9f}}, fx.colorKeys = {{0.12f, rgb(0x8C9098, 120)}, {0.5f, rgb(0x6E727A, 80)}};
        out.push_back({"smoke", "Smoke", fx});

        fx = Effect{};
        fx.count = 14, fx.lifetime = 0.7f, fx.lifetimeRandom = 0.4f, fx.radius = 0.2f, fx.spread = 0.8f, fx.speed = 1.8f, fx.speedRandom = 0.5f, fx.gravity = 0.4f, fx.drag = 3.0f;
        fx.sizeStart = 0.2f, fx.sizeEnd = 0.7f, fx.colorStart = rgb(0xC8B89A, 150), fx.colorEnd = rgb(0xC8B89A, 0), fx.softness = 1.0f, fx.spin = 0.1f, fx.additive = false;
        out.push_back({"dust", "Dust", fx});

        fx = Effect{};
        fx.count = 50, fx.lifetime = 0.8f, fx.lifetimeRandom = 0.4f, fx.radius = 0.15f, fx.spread = 0.45f, fx.speed = 5.0f, fx.speedRandom = 0.6f, fx.gravity = 14.0f, fx.drag = 0.3f;
        fx.sizeStart = 0.12f, fx.sizeEnd = 0.05f, fx.colorStart = rgb(0xE8F6FF, 230), fx.colorEnd = rgb(0x9FD0F0, 0), fx.softness = 0.3f, fx.additive = false;
        out.push_back({"splash", "Splash", fx});

        fx = Effect{};
        fx.count = 36, fx.lifetime = 1.4f, fx.lifetimeRandom = 0.5f, fx.radius = 0.6f, fx.spread = 0.5f, fx.speed = 1.2f, fx.speedRandom = 0.6f, fx.gravity = -0.8f, fx.drag = 1.0f;
        fx.sizeStart = 0.0f, fx.sizeEnd = 0.0f, fx.colorStart = rgb(0x9AE8FF), fx.colorEnd = rgb(0xB040FF, 0), fx.softness = 0.7f;
        fx.sizeKeys = {{0.15f, 0.16f}, {0.7f, 0.1f}}, fx.colorKeys = {{0.5f, rgb(0x7A8CFF)}};
        out.push_back({"magic", "Magic", fx});

        fx = Effect{};
        fx.count = 20, fx.lifetime = 2.5f, fx.lifetimeRandom = 0.3f, fx.radius = 0.8f, fx.spread = 0.8f, fx.speed = 1.5f, fx.speedRandom = 0.6f, fx.gravity = 1.4f, fx.drag = 1.5f;
        fx.sizeStart = 0.14f, fx.sizeEnd = 0.1f, fx.colorStart = rgb(0x86A84A), fx.colorEnd = rgb(0xB07A34, 0), fx.softness = 0.1f, fx.spin = 0.6f, fx.additive = false;
        fx.colorKeys = {{0.8f, rgb(0xB88A3A)}};
        out.push_back({"leaves", "Leaves", fx});
        return out;
    }();
    return list;
}

} // namespace mkfx

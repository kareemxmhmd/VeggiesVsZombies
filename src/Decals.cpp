#include "Decals.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kTwoPi = 6.28318530f;

float RandomFloat(float minVal, float maxVal) {
    const int r = GetRandomValue(0, 10000);
    const float t = static_cast<float>(r) / 10000.0f;
    return minVal + (maxVal - minVal) * t;
}

float Hash01(unsigned int seed, unsigned int index) {
    unsigned int x = seed ^ (index * 747796405u + 2891336453u);
    x = ((x >> ((x >> 28u) + 4u)) ^ x) * 277803737u;
    x = (x >> 22u) ^ x;
    return static_cast<float>(x & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

unsigned char ScaleAlpha(float baseAlpha, float factor) {
    const float clamped = std::clamp(baseAlpha * factor, 0.0f, 255.0f);
    return static_cast<unsigned char>(clamped);
}

Color DarkenColor(Color c, float factor, unsigned char alpha) {
    return Color{
        static_cast<unsigned char>(std::clamp(static_cast<float>(c.r) * factor, 0.0f, 255.0f)),
        static_cast<unsigned char>(std::clamp(static_cast<float>(c.g) * factor, 0.0f, 255.0f)),
        static_cast<unsigned char>(std::clamp(static_cast<float>(c.b) * factor, 0.0f, 255.0f)),
        alpha,
    };
}

void DrawScorchCrater(const Decal& d) {
    const float progress = std::clamp(d.elapsed / d.lifetime, 0.0f, 1.0f);
    const float fade = 1.0f - progress * progress;
    const float emberFade = std::clamp(1.0f - progress * 2.1f, 0.0f, 1.0f);

    const int cx = static_cast<int>(d.position.x);
    const int cy = static_cast<int>(d.position.y);
    const float r = d.radius;
    constexpr float kPerspectiveY = 0.68f;

    // Outer soot blast halo
    DrawEllipse(cx, cy, r * 1.02f, r * 1.02f * kPerspectiveY,
                Color{16, 14, 14, ScaleAlpha(115.0f, fade)});

    // Deterministic soot streaks radiating from center
    for (unsigned int i = 0; i < 6; ++i) {
        const float angle = d.rotation + (static_cast<float>(i) / 6.0f) * kTwoPi +
                            (Hash01(d.seed, i + 10u) - 0.5f) * 0.45f;
        const float dist = r * (0.58f + Hash01(d.seed, i + 20u) * 0.34f);
        const float blobR = r * (0.16f + Hash01(d.seed, i + 30u) * 0.14f);
        const int bx = static_cast<int>(d.position.x + std::cos(angle) * dist);
        const int by = static_cast<int>(d.position.y + std::sin(angle) * dist * kPerspectiveY);
        DrawEllipse(bx, by, blobR, blobR * kPerspectiveY, Color{14, 12, 12, ScaleAlpha(125.0f, fade)});
    }

    // Faint cooling ember edge ring
    if (emberFade > 0.01f) {
        DrawEllipse(cx, cy, r * 0.78f, r * 0.78f * kPerspectiveY,
                    Color{185, 68, 22, ScaleAlpha(72.0f, emberFade)});
        DrawEllipseLines(cx, cy, r * 0.68f, r * 0.68f * kPerspectiveY,
                         Color{236, 118, 38, ScaleAlpha(110.0f, emberFade)});

        // Hot ember flecks along crater rim
        for (unsigned int i = 0; i < 7; ++i) {
            const float angle = d.rotation + Hash01(d.seed, i + 40u) * kTwoPi;
            const float dist = r * (0.48f + Hash01(d.seed, i + 50u) * 0.28f);
            const float fleckR = 1.4f + Hash01(d.seed, i + 60u) * 2.2f;
            const Vector2 fleckPos{
                d.position.x + std::cos(angle) * dist,
                d.position.y + std::sin(angle) * dist * kPerspectiveY,
            };
            DrawCircleV(fleckPos, fleckR, Color{252, 148, 52, ScaleAlpha(140.0f, emberFade)});
        }
    }

    // Layered dark charred core
    DrawEllipse(cx, cy, r * 0.62f, r * 0.62f * kPerspectiveY,
                Color{12, 10, 11, ScaleAlpha(205.0f, fade)});
    DrawEllipse(cx, cy, r * 0.34f, r * 0.34f * kPerspectiveY,
                Color{6, 5, 6, ScaleAlpha(230.0f, fade)});
}

void DrawZombieSplatter(const Decal& d) {
    const float progress = std::clamp(d.elapsed / d.lifetime, 0.0f, 1.0f);
    const float fade = 1.0f - progress * progress;
    const float baseAlpha = (static_cast<float>(d.color.a) / 255.0f) * 158.0f * fade;
    if (baseAlpha <= 1.0f) {
        return;
    }

    const int cx = static_cast<int>(d.position.x);
    const int cy = static_cast<int>(d.position.y);
    const float r = d.radius;
    constexpr float kPerspectiveY = 0.70f;

    const Color outerCol = DarkenColor(d.color, 0.78f, ScaleAlpha(baseAlpha, 0.72f));
    const Color mainCol = Color{d.color.r, d.color.g, d.color.b, ScaleAlpha(baseAlpha, 0.92f)};
    const Color coreCol = DarkenColor(d.color, 0.56f, ScaleAlpha(baseAlpha, 0.85f));

    // Translucent outer puddle
    DrawEllipse(cx, cy, r * 1.05f, r * 1.05f * kPerspectiveY, outerCol);

    // Multi-blob satellite splatter stains
    for (unsigned int i = 0; i < 6; ++i) {
        const float angle = d.rotation + (static_cast<float>(i) / 6.0f) * kPi * 2.0f +
                            (Hash01(d.seed, i + 100u) - 0.5f) * 0.75f;
        const float dist = r * (0.45f + Hash01(d.seed, i + 110u) * 0.85f);
        const float blobR = r * (0.24f + Hash01(d.seed, i + 120u) * 0.32f);
        const int bx = static_cast<int>(d.position.x + std::cos(angle) * dist);
        const int by = static_cast<int>(d.position.y + std::sin(angle) * dist * kPerspectiveY);
        DrawEllipse(bx, by, blobR, blobR * kPerspectiveY, mainCol);
    }

    // Small outlying droplets
    for (unsigned int i = 0; i < 4; ++i) {
        const float angle = d.rotation + Hash01(d.seed, i + 130u) * kTwoPi;
        const float dist = r * (1.15f + Hash01(d.seed, i + 140u) * 0.65f);
        const float dropR = r * (0.11f + Hash01(d.seed, i + 150u) * 0.10f);
        const int dx = static_cast<int>(d.position.x + std::cos(angle) * dist);
        const int dy = static_cast<int>(d.position.y + std::sin(angle) * dist * kPerspectiveY);
        DrawEllipse(dx, dy, dropR, dropR * kPerspectiveY, outerCol);
    }

    // Darker pooled center
    DrawEllipse(cx, cy, r * 0.54f, r * 0.54f * kPerspectiveY, coreCol);
}

} // namespace

void DecalSystem::Init() {
    decals_.clear();
    decals_.reserve(64);
}

void DecalSystem::Clear() {
    decals_.clear();
}

void DecalSystem::Update(float dt) {
    if (dt <= 0.0f) {
        return;
    }

    for (Decal& d : decals_) {
        if (!d.alive) {
            continue;
        }
        d.elapsed += dt;
        if (d.elapsed >= d.lifetime) {
            d.alive = false;
        }
    }

    decals_.erase(std::remove_if(decals_.begin(), decals_.end(), [](const Decal& d) { return !d.alive; }),
                  decals_.end());
}

void DecalSystem::Draw() const {
    for (const Decal& d : decals_) {
        if (!d.alive || d.lifetime <= 0.0f) {
            continue;
        }
        if (d.type == DecalType::ScorchCrater) {
            DrawScorchCrater(d);
        } else {
            DrawZombieSplatter(d);
        }
    }
}

void DecalSystem::AddScorchCrater(Vector2 pos, float radius) {
    while (decals_.size() >= kMaxDecals) {
        decals_.erase(decals_.begin());
    }

    Decal d;
    d.type = DecalType::ScorchCrater;
    d.position = pos;
    d.radius = std::max(10.0f, radius);
    d.color = Color{20, 16, 15, 225};
    d.elapsed = 0.0f;
    d.lifetime = RandomFloat(12.0f, 15.0f);
    d.alive = true;
    d.rotation = RandomFloat(0.0f, kTwoPi);
    d.seed = static_cast<unsigned int>(GetRandomValue(1, 1000000));
    decals_.push_back(d);
}

void DecalSystem::AddZombieSplatter(Vector2 pos, Color stainColor) {
    while (decals_.size() >= kMaxDecals) {
        decals_.erase(decals_.begin());
    }

    Decal d;
    d.type = DecalType::ZombieSplatter;
    d.position = pos;
    d.radius = RandomFloat(15.0f, 23.0f);
    d.color = stainColor;
    d.elapsed = 0.0f;
    d.lifetime = RandomFloat(10.0f, 14.0f);
    d.alive = true;
    d.rotation = RandomFloat(0.0f, kTwoPi);
    d.seed = static_cast<unsigned int>(GetRandomValue(1, 1000000));
    decals_.push_back(d);
}

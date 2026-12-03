#include "Weather.h"
#include "Config.h"
#include "Vec2Math.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr float kTwoPi = 6.28318530f;
constexpr float kLightningTotalDuration = 0.78f;

float RandomFloat(float minVal, float maxVal) {
    const int r = GetRandomValue(0, 10000);
    const float t = static_cast<float>(r) / 10000.0f;
    return minVal + (maxVal - minVal) * t;
}

unsigned char ClampAlpha(float alpha) {
    return static_cast<unsigned char>(std::clamp(alpha, 0.0f, 255.0f));
}

void DrawSlantedShaft(float topX, float topWidth, float bottomX, float bottomWidth, float topY, float botY,
                      Color color) {
    const Vector2 topLeft{topX - topWidth * 0.5f, topY};
    const Vector2 topRight{topX + topWidth * 0.5f, topY};
    const Vector2 botLeft{bottomX - bottomWidth * 0.5f, botY};
    const Vector2 botRight{bottomX + bottomWidth * 0.5f, botY};

    // Counter-clockwise in screen space, matching Raylib's DrawRectanglePro quad winding
    DrawTriangle(topLeft, botLeft, botRight, color);
    DrawTriangle(topLeft, botRight, topRight, color);
}

Vector2 GetRainDirection() {
    return Vec2::SafeNormalize(Vector2{-0.24f, 1.0f}, Vector2{0.0f, 1.0f});
}

} // namespace

void WeatherSystem::ResetRainDrop(RainDrop& drop, bool randomInitialY) const {
    const float minY = Config::HudBounds.height;
    const float maxY = static_cast<float>(Config::ScreenHeight);

    const float spawnX = RandomFloat(Config::HouseBounds.width - 30.0f, static_cast<float>(Config::ScreenWidth) + 190.0f);
    drop.position = Vector2{
        spawnX,
        randomInitialY ? RandomFloat(minY, maxY) : minY,
    };
    drop.length = RandomFloat(13.0f, 23.0f);
    drop.speed = RandomFloat(610.0f, 860.0f);
    drop.alpha = static_cast<unsigned char>(GetRandomValue(26, 54));

    // Roughly 65% of drops terminate in a splash on the lawn; others sweep past the bottom edge
    if (GetRandomValue(0, 99) < 65) {
        drop.targetY = RandomFloat(Config::LawnBounds.y + 8.0f, Config::LawnBounds.y + Config::LawnBounds.height - 6.0f);
    } else {
        drop.targetY = maxY + 12.0f;
    }

    if (randomInitialY && drop.position.y >= drop.targetY) {
        drop.position.y = RandomFloat(minY, std::max(minY + 4.0f, drop.targetY - 4.0f));
    }
}

void WeatherSystem::Init() {
    elapsed_ = 0.0f;
    nextLightningTimer_ = RandomFloat(20.0f, 30.0f);
    lightningElapsed_ = 0.0f;
    lightningIntensity_ = 0.0f;
    lightningActive_ = false;
    lightningJustTriggered_ = false;

    moonbeams_.clear();
    moonbeams_.reserve(4);
    moonbeams_.push_back(Moonbeam{380.0f, 68.0f, 155.0f, -155.0f, 0.3f, 0.42f, 11});
    moonbeams_.push_back(Moonbeam{640.0f, 88.0f, 200.0f, -175.0f, 1.8f, 0.34f, 14});
    moonbeams_.push_back(Moonbeam{915.0f, 72.0f, 168.0f, -165.0f, 3.4f, 0.48f, 12});
    moonbeams_.push_back(Moonbeam{1165.0f, 82.0f, 185.0f, -180.0f, 4.9f, 0.38f, 10});

    rainDrops_.clear();
    rainDrops_.resize(110);
    for (RainDrop& drop : rainDrops_) {
        ResetRainDrop(drop, true);
    }

    splashes_.clear();
    splashes_.reserve(40);

    mistClouds_.clear();
    mistClouds_.reserve(16);
    const float hudBottom = Config::HudBounds.height;
    const float screenW = static_cast<float>(Config::ScreenWidth);
    const float screenH = static_cast<float>(Config::ScreenHeight);

    for (int i = 0; i < 16; ++i) {
        MistCloud cloud;
        const bool foregroundLayer = (i % 2 == 0);
        cloud.radiusX = foregroundLayer ? RandomFloat(140.0f, 225.0f) : RandomFloat(105.0f, 175.0f);
        cloud.radiusY = foregroundLayer ? RandomFloat(40.0f, 62.0f) : RandomFloat(30.0f, 48.0f);
        cloud.speedX = foregroundLayer ? RandomFloat(-26.0f, -17.0f) : RandomFloat(-14.0f, -8.0f);
        cloud.bobAmp = RandomFloat(3.5f, 7.5f);

        const float minCenterY = hudBottom + cloud.radiusY + cloud.bobAmp + 4.0f;
        const float maxCenterY = screenH - cloud.radiusY * 0.45f;
        cloud.position = Vector2{
            RandomFloat(-120.0f, screenW + 120.0f),
            RandomFloat(minCenterY, maxCenterY),
        };
        cloud.phase = RandomFloat(0.0f, kTwoPi);
        cloud.baseAlpha = static_cast<unsigned char>(foregroundLayer ? GetRandomValue(13, 21) : GetRandomValue(9, 16));
        mistClouds_.push_back(cloud);
    }
}

void WeatherSystem::Update(float dt) {
    if (dt <= 0.0f) {
        lightningJustTriggered_ = false;
        return;
    }

    lightningJustTriggered_ = false;
    elapsed_ += dt;
    const Vector2 rainDir = GetRainDirection();
    const float minWrapX = -220.0f;
    const float maxScreenY = static_cast<float>(Config::ScreenHeight);

    // Update diagonal rain streaks and spawn ground splash rings on LawnBounds
    for (RainDrop& drop : rainDrops_) {
        drop.position.x += rainDir.x * drop.speed * dt;
        drop.position.y += rainDir.y * drop.speed * dt;

        if (drop.position.y >= drop.targetY || drop.position.y >= maxScreenY || drop.position.x < minWrapX) {
            if (drop.position.y >= drop.targetY &&
                CheckCollisionPointRec(drop.position, Config::LawnBounds) &&
                splashes_.size() < 36) {
                RainSplash splash;
                splash.position = drop.position;
                splash.elapsed = 0.0f;
                splash.lifetime = RandomFloat(0.20f, 0.34f);
                splash.maxRadius = RandomFloat(4.5f, 7.5f);
                splash.alive = true;
                splashes_.push_back(splash);
            }
            ResetRainDrop(drop, false);
        }
    }

    for (RainSplash& splash : splashes_) {
        if (!splash.alive) {
            continue;
        }
        splash.elapsed += dt;
        if (splash.elapsed >= splash.lifetime) {
            splash.alive = false;
        }
    }
    splashes_.erase(
        std::remove_if(splashes_.begin(), splashes_.end(), [](const RainSplash& s) { return !s.alive; }),
        splashes_.end());

    // Update parallax mist clouds
    const float screenW = static_cast<float>(Config::ScreenWidth);
    for (MistCloud& cloud : mistClouds_) {
        cloud.phase += dt * 0.45f;
        cloud.position.x += cloud.speedX * dt;
        const float wrapMargin = cloud.radiusX * 1.7f;
        if (cloud.position.x < -wrapMargin) {
            cloud.position.x = screenW + wrapMargin;
        }
    }

    // Update rare distant lightning every 20-30s
    if (!lightningActive_) {
        nextLightningTimer_ -= dt;
        if (nextLightningTimer_ <= 0.0f) {
            lightningActive_ = true;
            lightningJustTriggered_ = true;
            lightningElapsed_ = 0.0f;
            lightningIntensity_ = 0.0f;
            nextLightningTimer_ = RandomFloat(20.0f, 30.0f);
        }
    }

    if (lightningActive_) {
        lightningElapsed_ += dt;
        const float t = lightningElapsed_;
        if (t < 0.05f) {
            lightningIntensity_ = 0.85f * (t / 0.05f);
        } else if (t < 0.13f) {
            const float u = (t - 0.05f) / 0.08f;
            lightningIntensity_ = 0.85f + (0.18f - 0.85f) * u;
        } else if (t < 0.19f) {
            const float u = (t - 0.13f) / 0.06f;
            lightningIntensity_ = 0.18f + (1.0f - 0.18f) * u;
        } else if (t < kLightningTotalDuration) {
            const float u = (t - 0.19f) / (kLightningTotalDuration - 0.19f);
            const float decay = std::max(0.0f, 1.0f - u);
            lightningIntensity_ = std::pow(decay, 2.3f);
        } else {
            lightningIntensity_ = 0.0f;
            lightningActive_ = false;
        }
        lightningIntensity_ = std::clamp(lightningIntensity_, 0.0f, 1.0f);
    }
}

void WeatherSystem::DrawMoonbeams() const {
    const float topY = Config::HudBounds.height;
    const float botY = static_cast<float>(Config::ScreenHeight);
    const float lightningBoost = 1.0f + lightningIntensity_ * 0.65f;

    for (const Moonbeam& beam : moonbeams_) {
        const float shimmer = 0.78f + 0.22f * std::sin(elapsed_ * beam.speed + beam.phase);
        const float outerAlpha = static_cast<float>(beam.baseAlpha) * shimmer * lightningBoost;
        const float innerAlpha = outerAlpha * 0.75f;
        const float bottomX = beam.topX + beam.slantOffset;

        DrawSlantedShaft(beam.topX, beam.topWidth, bottomX, beam.bottomWidth, topY, botY,
                         Color{164, 198, 228, ClampAlpha(outerAlpha)});
        DrawSlantedShaft(beam.topX, beam.topWidth * 0.46f, bottomX, beam.bottomWidth * 0.46f, topY, botY,
                         Color{194, 220, 244, ClampAlpha(innerAlpha)});
    }
}

void WeatherSystem::DrawRain() const {
    const Vector2 rainDir = GetRainDirection();
    const float hudBottom = Config::HudBounds.height;
    const float lightningBoost = 1.0f + lightningIntensity_ * 0.85f;

    for (const RainDrop& drop : rainDrops_) {
        Vector2 head = drop.position;
        if (head.y <= hudBottom) {
            continue;
        }

        Vector2 tail{
            head.x - rainDir.x * drop.length,
            head.y - rainDir.y * drop.length,
        };

        // Clamp tail at Top HUD bottom edge so rain never draws over the HUD
        if (tail.y < hudBottom) {
            const float t = (hudBottom - tail.y) / std::max(0.001f, head.y - tail.y);
            tail.x = tail.x + (head.x - tail.x) * t;
            tail.y = hudBottom;
        }

        const unsigned char alpha = ClampAlpha(static_cast<float>(drop.alpha) * lightningBoost);
        DrawLineEx(tail, head, 1.15f, Color{176, 204, 224, alpha});
    }

    for (const RainSplash& splash : splashes_) {
        if (!splash.alive || splash.lifetime <= 0.0f) {
            continue;
        }
        const float t = std::clamp(splash.elapsed / splash.lifetime, 0.0f, 1.0f);
        const float radius = 1.4f + (splash.maxRadius - 1.4f) * t;
        const float alpha = 88.0f * (1.0f - t) * lightningBoost;
        DrawEllipseLines(static_cast<int>(splash.position.x), static_cast<int>(splash.position.y),
                         radius, radius * 0.52f, Color{182, 210, 228, ClampAlpha(alpha)});
    }
}

void WeatherSystem::DrawForegroundMist() const {
    const float hudBottom = Config::HudBounds.height;
    const float lightningBoost = 1.0f + lightningIntensity_ * 0.45f;

    for (const MistCloud& cloud : mistClouds_) {
        const float bobY = std::sin(cloud.phase) * cloud.bobAmp;
        const float centerY = std::max(hudBottom + cloud.radiusY + 1.0f, cloud.position.y + bobY);
        const float centerX = cloud.position.x;

        const float pulse = 0.85f + 0.15f * std::cos(cloud.phase * 0.7f);
        const float mainAlpha = static_cast<float>(cloud.baseAlpha) * pulse * lightningBoost;
        const float softAlpha = mainAlpha * 0.65f;

        // Soft multi-lobe cloud silhouette so mist blends smoothly without harsh edges
        DrawEllipse(static_cast<int>(centerX), static_cast<int>(centerY), cloud.radiusX, cloud.radiusY,
                    Color{136, 156, 162, ClampAlpha(softAlpha)});
        DrawEllipse(static_cast<int>(centerX - cloud.radiusX * 0.34f),
                    static_cast<int>(std::max(hudBottom + cloud.radiusY * 0.72f, centerY + 4.0f)),
                    cloud.radiusX * 0.68f, cloud.radiusY * 0.72f,
                    Color{148, 168, 174, ClampAlpha(mainAlpha)});
        DrawEllipse(static_cast<int>(centerX + cloud.radiusX * 0.32f),
                    static_cast<int>(std::max(hudBottom + cloud.radiusY * 0.68f, centerY - 3.0f)),
                    cloud.radiusX * 0.62f, cloud.radiusY * 0.68f,
                    Color{142, 164, 170, ClampAlpha(mainAlpha)});
    }
}

void WeatherSystem::DrawLightningFlash() const {
    if (lightningIntensity_ <= 0.005f) {
        return;
    }

    const int topY = static_cast<int>(Config::HudBounds.height);
    const int playfieldH = Config::ScreenHeight - topY;

    const unsigned char washAlpha = ClampAlpha(74.0f * lightningIntensity_);
    DrawRectangle(0, topY, Config::ScreenWidth, playfieldH, Color{212, 228, 255, washAlpha});

    const unsigned char skyGlowAlpha = ClampAlpha(96.0f * lightningIntensity_);
    DrawRectangleGradientV(0, topY, Config::ScreenWidth, 220, Color{226, 238, 255, skyGlowAlpha},
                           Color{226, 238, 255, 0});
}

float WeatherSystem::GetLightningIntensity() const {
    return std::clamp(lightningIntensity_, 0.0f, 1.0f);
}

bool WeatherSystem::WasLightningJustTriggered() const {
    return lightningJustTriggered_;
}

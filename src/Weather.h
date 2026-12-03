#pragma once

#include "raylib.h"
#include <vector>

class WeatherSystem {
public:
    void Init();
    void Update(float dt);

    void DrawMoonbeams() const;
    void DrawRain() const;
    void DrawForegroundMist() const;
    void DrawLightningFlash() const;

    float GetLightningIntensity() const;
    bool WasLightningJustTriggered() const;

private:
    struct Moonbeam {
        float topX = 0.0f;
        float topWidth = 64.0f;
        float bottomWidth = 140.0f;
        float slantOffset = -170.0f;
        float phase = 0.0f;
        float speed = 0.5f;
        unsigned char baseAlpha = 12;
    };

    struct RainDrop {
        Vector2 position{0.0f, 0.0f};
        float length = 18.0f;
        float speed = 720.0f;
        float targetY = 720.0f;
        unsigned char alpha = 42;
    };

    struct RainSplash {
        Vector2 position{0.0f, 0.0f};
        float elapsed = 0.0f;
        float lifetime = 0.25f;
        float maxRadius = 6.0f;
        bool alive = true;
    };

    struct MistCloud {
        Vector2 position{0.0f, 0.0f};
        float speedX = -18.0f;
        float radiusX = 140.0f;
        float radiusY = 44.0f;
        float phase = 0.0f;
        float bobAmp = 6.0f;
        unsigned char baseAlpha = 16;
    };

    void ResetRainDrop(RainDrop& drop, bool randomInitialY) const;

    std::vector<Moonbeam> moonbeams_;
    std::vector<RainDrop> rainDrops_;
    std::vector<RainSplash> splashes_;
    std::vector<MistCloud> mistClouds_;

    float elapsed_ = 0.0f;
    float nextLightningTimer_ = 24.0f;
    float lightningElapsed_ = 0.0f;
    float lightningIntensity_ = 0.0f;
    bool lightningActive_ = false;
    bool lightningJustTriggered_ = false;
};

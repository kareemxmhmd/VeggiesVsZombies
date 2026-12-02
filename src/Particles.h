#pragma once

#include "raylib.h"
#include <string>
#include <vector>

class AssetManager;

struct Particle {
    Vector2 position{0.0f, 0.0f};
    Vector2 velocity{0.0f, 0.0f};
    Color color{255, 255, 255, 255};
    float startSize = 4.0f;
    float endSize = 0.0f;
    float drag = 2.0f;
    float elapsed = 0.0f;
    float lifetime = 0.5f;
    bool additive = false;
    bool alive = true;
};

struct AmbientMote {
    Vector2 position{0.0f, 0.0f};
    Vector2 velocity{0.0f, 0.0f};
    float radius = 2.0f;
    float phase = 0.0f;
    unsigned char baseAlpha = 45;
};

struct FloatingText {
    Vector2 position{0.0f, 0.0f};
    Vector2 velocity{0.0f, -42.0f};
    std::string text;
    Color color{255, 255, 255, 255};
    float fontSize = 16.0f;
    float elapsed = 0.0f;
    float lifetime = 0.85f;
    bool alive = true;
};

struct CameraShake {
    float intensity = 0.0f;
    float duration = 0.0f;
    float timer = 0.0f;

    void Trigger(float newIntensity, float newDuration);
    void Update(float dt);
    void Reset();
    Vector2 GetOffset() const;
};

class ParticleSystem {
public:
    void Init();
    void Clear();
    void Update(float dt);
    void Draw(const AssetManager& assets) const;
    void DrawFloatingTexts(const Font& uiFont) const;

    void EmitJuiceSplash(Vector2 pos, Color color, int count = 10);
    void EmitMuzzleFlash(Vector2 pos, Color color, float radius = 14.0f);
    void EmitExplosion(Vector2 pos, float blastRadius);
    void EmitWallHitSparks(Vector2 pos, bool shielded);
    void EmitChainsawSparks(Vector2 bladePos);
    void EmitFloatingText(Vector2 pos, const char* text, Color color, float fontSize = 17.0f,
                          float lifetime = 0.85f);

private:
    std::vector<Particle> particles_;
    std::vector<AmbientMote> motes_;
    std::vector<FloatingText> floatingTexts_;
};

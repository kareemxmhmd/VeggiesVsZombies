#pragma once

#include "raylib.h"
#include <cstddef>
#include <vector>

enum class DecalType {
    ScorchCrater = 0,
    ZombieSplatter
};

struct Decal {
    DecalType type = DecalType::ZombieSplatter;
    Vector2 position{0.0f, 0.0f};
    float radius = 16.0f;
    Color color{255, 255, 255, 255};
    float elapsed = 0.0f;
    float lifetime = 12.0f;
    bool alive = true;
    float rotation = 0.0f;
    unsigned int seed = 0;
};

class DecalSystem {
public:
    static constexpr std::size_t kMaxDecals = 60;

    void Init();
    void Clear();
    void Update(float dt);
    void Draw() const;

    void AddScorchCrater(Vector2 pos, float radius);
    void AddZombieSplatter(Vector2 pos, Color stainColor);

private:
    std::vector<Decal> decals_;
};

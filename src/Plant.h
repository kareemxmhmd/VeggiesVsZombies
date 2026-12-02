#pragma once

#include "Assets.h"
#include "Config.h"
#include "raylib.h"
#include <array>
#include <cstddef>
#include <vector>

struct Zombie;
struct Projectile;
struct ExplosionEffect;

enum class PlantType {
    Eggplant = 0,
    Cabbage,
    Cucumber,
    PotatoMine,
    Count
};

inline constexpr std::size_t PlantTypeCount = static_cast<std::size_t>(PlantType::Count);

struct PlantDefinition {
    PlantType type;
    const char* name;
    const char* shortLabel;
    const char* hotkeyLabel;
    int hotkey;
    int cost;
    float maxHp;
    float radius;
    float range;
    float fireCooldown;
    float damage;
    float armDuration;
    float triggerRadius;
    float blastRadius;
    Color fillColor;
    Color borderColor;
};

struct Plant {
    PlantType type = PlantType::Eggplant;
    Vector2 position{0.0f, 0.0f};
    float radius = Config::DefaultPlantRadius;
    float hp = 0.0f;
    float maxHp = 0.0f;
    int cost = 0;

    float range = 0.0f;
    float fireCooldown = 0.0f;
    float fireTimer = 0.0f;
    float damage = 0.0f;

    float armTimer = 0.0f;
    float armDuration = 0.0f;
    float triggerRadius = 0.0f;
    float blastRadius = 0.0f;
    float scaleX = 1.0f;
    float scaleY = 1.0f;
    float attackAnimTimer = 0.0f;
    AnimState animState = AnimState::Idle;
    int frameIndex = 0;
    float frameTimer = 0.0f;
    bool armed = true;
    bool alive = true;
};

const std::array<PlantDefinition, PlantTypeCount>& GetAllPlantDefinitions();
const PlantDefinition& GetPlantDefinition(PlantType type);
Plant CreatePlant(PlantType type, Vector2 position);
void UpdatePlant(Plant& plant, float dt, std::vector<Zombie>& zombies, std::vector<Projectile>& projectiles,
                 std::vector<ExplosionEffect>& effects);
void DrawPlant(const Plant& plant, const AssetManager& assets, float timeSeconds);

#pragma once

#include "Assets.h"
#include "raylib.h"
#include <cstdint>
#include <vector>

struct Plant;
struct Projectile;

enum class ZombieType {
    Villager = 0,
    AxeThrower,
    Chainsaw,
    Count
};

struct ZombieDefinition {
    ZombieType type;
    const char* name;
    const char* shortLabel;
    float radius;
    float maxHp;
    float baseSpeed;
    float attackDamage;
    float attackCooldown;
    float attackRange;
    int waterReward;
    Color fillColor;
    Color borderColor;
};

struct Zombie {
    std::uint32_t id = 0;
    ZombieType type = ZombieType::Villager;
    Vector2 position{0.0f, 0.0f};
    float radius = 20.0f;
    float hp = 0.0f;
    float maxHp = 0.0f;
    float baseSpeed = 0.0f;
    float slowTimer = 0.0f;
    float slowFactor = 1.0f;
    float hitFlashTimer = 0.0f;
    float strikeAnimTimer = 0.0f;
    float animPhase = 0.0f;
    float attackDamage = 0.0f;
    float attackCooldown = 1.0f;
    float attackTimer = 0.0f;
    float attackRange = 0.0f;
    int waterReward = 0;
    AnimState animState = AnimState::Idle;
    int frameIndex = 0;
    float frameTimer = 0.0f;
    bool isBoss = false;
    bool alive = true;
};

struct WallHitEvent {
    Vector2 position{0.0f, 0.0f};
    bool heavy = false;
};

const ZombieDefinition& GetZombieDefinition(ZombieType type);
Zombie CreateZombie(ZombieType type, Vector2 position);
float GetZombieEffectiveSpeed(const Zombie& zombie);
void ApplyZombieDamage(Zombie& zombie, float damage);
void ApplyZombieSlow(Zombie& zombie, float duration, float slowFactor);
void UpdateZombie(Zombie& zombie, float dt, std::vector<Plant>& plants, std::vector<Projectile>& projectiles,
                  float& wallHp, bool wallShieldActive, std::vector<WallHitEvent>& wallHits);
void DrawZombie(const Zombie& zombie, const AssetManager& assets);

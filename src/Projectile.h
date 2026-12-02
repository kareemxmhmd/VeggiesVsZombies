#pragma once

#include "raylib.h"
#include <array>
#include <cstdint>

class AssetManager;

enum class ProjectileType {
    EggplantShot = 0,
    CucumberDroplet,
    ThrownAxe,
    HeroGrenade,
    HeroArrow
};

enum class ProjectileTeam {
    Player = 0,
    Enemy
};

struct Projectile {
    ProjectileType type = ProjectileType::EggplantShot;
    ProjectileTeam team = ProjectileTeam::Player;
    Vector2 position{0.0f, 0.0f};
    Vector2 velocity{0.0f, 0.0f};
    float radius = 5.0f;
    float damage = 0.0f;
    float remainingRange = 0.0f;
    float slowDuration = 0.0f;
    float slowFactor = 1.0f;
    float age = 0.0f;

    // Motion trail ring
    std::array<Vector2, 7> trail{};
    std::uint8_t trailCount = 0;

    // Hero Grenade arcing fields
    Vector2 startPosition{0.0f, 0.0f};
    Vector2 targetPosition{0.0f, 0.0f};
    float flightElapsed = 0.0f;
    float flightDuration = 0.0f;
    float arcHeight = 0.0f;
    float blastRadius = 0.0f;

    // Hero Sniper Arrow targeting field
    std::uint32_t targetZombieId = 0;

    bool alive = true;
};

struct ExplosionEffect {
    Vector2 position{0.0f, 0.0f};
    float maxRadius = 95.0f;
    float elapsed = 0.0f;
    float duration = 0.45f;
    bool alive = true;
};

Projectile CreateEggplantShot(Vector2 origin, Vector2 target, float damage);
Projectile CreateCucumberDroplet(Vector2 origin, Vector2 direction, float range, float damage);
Projectile CreateThrownAxe(Vector2 origin, Vector2 target, float damage);
Projectile CreateHeroGrenade(Vector2 origin, Vector2 target, float damage, float blastRadius);
Projectile CreateHeroArrow(Vector2 origin, Vector2 target, std::uint32_t targetZombieId, float damage);
ExplosionEffect CreateExplosionEffect(Vector2 position, float maxRadius, float duration = 0.45f);

void UpdateProjectileMotion(Projectile& projectile, float dt);
void UpdateExplosionEffect(ExplosionEffect& effect, float dt);
void DrawProjectile(const Projectile& projectile);
void DrawExplosionEffect(const ExplosionEffect& effect, const AssetManager& assets);

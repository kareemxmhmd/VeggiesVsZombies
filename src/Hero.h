#pragma once

#include "Assets.h"
#include "Projectile.h"
#include "Zombie.h"
#include "raylib.h"
#include <array>
#include <cstddef>
#include <vector>

enum class HeroType {
    Grenadier = 0,
    Archer,
    Defender,
    Count
};

inline constexpr std::size_t HeroTypeCount = static_cast<std::size_t>(HeroType::Count);

struct Hero {
    HeroType type = HeroType::Grenadier;
    const char* name = "";
    const char* hotkeyLabel = "";
    int hotkey = KEY_ONE;
    Vector2 housePosition{0.0f, 0.0f};
    float cooldownDuration = 0.0f;
    float currentCooldown = 0.0f;
    float activeDuration = 0.0f;
    float activeTimer = 0.0f;
    int maxAmmo = 0;
    int currentAmmo = 0;
    float craftDuration = 0.0f;
    float craftTimer = 0.0f;
    bool isCrafting = false;
    float scaleX = 1.0f;
    float scaleY = 1.0f;
    float attackAnimTimer = 0.0f;
    AnimState animState = AnimState::Idle;
    int frameIndex = 0;
    float frameTimer = 0.0f;
};

class HeroManager {
public:
    HeroManager();

    void Init();
    void Update(float dt);

    bool CanActivate(HeroType type) const;
    bool TryActivate(HeroType type, bool triggeredFromHudClick, Vector2 mousePosition,
                     const std::vector<Zombie>& zombies, std::vector<Projectile>& projectiles);

    const std::array<Hero, HeroTypeCount>& GetHeroes() const;
    const Hero& GetHero(HeroType type) const;
    bool IsWallShieldActive() const;
    float GetWallShieldRemaining() const;
    float GetWallShieldDuration() const;

    void DrawHouseHeroes(const AssetManager& assets, float timeSeconds) const;

private:
    std::array<Hero, HeroTypeCount> heroes_;
};

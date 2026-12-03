#include "Hero.h"
#include "Assets.h"
#include "Config.h"
#include "Vec2Math.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>

namespace {

constexpr float kGrenadierRefireDelay = 0.30f;
constexpr float kGrenadierCraftDuration = 20.0f;
constexpr int kGrenadierMaxAmmo = 3;
constexpr float kGrenadierDamage = 240.0f;
constexpr float kGrenadierBlastRadius = 135.0f;

constexpr float kArcherRefireDelay = 0.25f;
constexpr float kArcherCraftDuration = 20.0f;
constexpr int kArcherMaxAmmo = 5;
constexpr float kArcherDamage = 450.0f;

constexpr float kDefenderCooldown = 30.0f;
constexpr float kDefenderActiveDuration = 7.0f;

std::optional<Vector2> FindDensestZombieCluster(const std::vector<Zombie>& zombies, float clusterRadius) {
    int bestCount = 0;
    float bestTotalHp = -1.0f;
    Vector2 bestCentroid{0.0f, 0.0f};

    for (const Zombie& candidate : zombies) {
        if (!candidate.alive) {
            continue;
        }

        int count = 0;
        float totalHp = 0.0f;
        Vector2 sumPos{0.0f, 0.0f};

        for (const Zombie& other : zombies) {
            if (!other.alive) {
                continue;
            }
            if (Vec2::Distance(candidate.position, other.position) <= clusterRadius) {
                ++count;
                totalHp += other.hp;
                sumPos = Vec2::Add(sumPos, other.position);
            }
        }

        if (count > bestCount || (count == bestCount && totalHp > bestTotalHp)) {
            bestCount = count;
            bestTotalHp = totalHp;
            bestCentroid = Vec2::Scale(sumPos, 1.0f / static_cast<float>(count));
        }
    }

    if (bestCount == 0) {
        return std::nullopt;
    }

    bestCentroid.x = std::clamp(bestCentroid.x, Config::LawnBounds.x, Config::LawnBounds.x + Config::LawnBounds.width);
    bestCentroid.y = std::clamp(bestCentroid.y, Config::LawnBounds.y, Config::LawnBounds.y + Config::LawnBounds.height);
    return bestCentroid;
}

const Zombie* FindHighestHpZombie(const std::vector<Zombie>& zombies) {
    const Zombie* best = nullptr;

    for (const Zombie& zombie : zombies) {
        if (!zombie.alive) {
            continue;
        }
        if (best == nullptr) {
            best = &zombie;
            continue;
        }

        if (zombie.hp > best->hp) {
            best = &zombie;
        } else if (zombie.hp == best->hp) {
            const bool candidateChainsaw = (zombie.type == ZombieType::Chainsaw);
            const bool bestChainsaw = (best->type == ZombieType::Chainsaw);
            if (candidateChainsaw && !bestChainsaw) {
                best = &zombie;
            } else if (candidateChainsaw == bestChainsaw && zombie.position.x < best->position.x) {
                best = &zombie;
            }
        }
    }

    return best;
}

} // namespace

HeroManager::HeroManager() {
    Init();
}

void HeroManager::Init() {
    heroes_ = {{
        {
            HeroType::Grenadier,
            Config::HeroNames[0],
            Config::HeroHotkeys[0],
            KEY_ONE,
            Config::HeroPositions[0],
            kGrenadierRefireDelay,
            0.0f,
            0.0f,
            0.0f,
            kGrenadierMaxAmmo,
            kGrenadierMaxAmmo,
            kGrenadierCraftDuration,
            0.0f,
            false,
        },
        {
            HeroType::Archer,
            Config::HeroNames[1],
            Config::HeroHotkeys[1],
            KEY_TWO,
            Config::HeroPositions[1],
            kArcherRefireDelay,
            0.0f,
            0.0f,
            0.0f,
            kArcherMaxAmmo,
            kArcherMaxAmmo,
            kArcherCraftDuration,
            0.0f,
            false,
        },
        {
            HeroType::Defender,
            Config::HeroNames[2],
            Config::HeroHotkeys[2],
            KEY_THREE,
            Config::HeroPositions[2],
            kDefenderCooldown,
            0.0f,
            kDefenderActiveDuration,
            0.0f,
            0,
            0,
            0.0f,
            0.0f,
            false,
        },
    }};
}

void HeroManager::Update(float dt) {
    const float springDecay = std::min(1.0f, dt * 11.0f);
    constexpr float kHeroFrameDuration = 0.13f;
    for (Hero& hero : heroes_) {
        hero.scaleX += (1.0f - hero.scaleX) * springDecay;
        hero.scaleY += (1.0f - hero.scaleY) * springDecay;
        if (hero.activeTimer > 0.0f) {
            hero.activeTimer = std::max(0.0f, hero.activeTimer - dt);
        }
        if (hero.attackAnimTimer > 0.0f) {
            hero.attackAnimTimer = std::max(0.0f, hero.attackAnimTimer - dt);
        }
        if (hero.currentCooldown > 0.0f) {
            hero.currentCooldown = std::max(0.0f, hero.currentCooldown - dt);
        }
        if (hero.isCrafting) {
            hero.craftTimer = std::max(0.0f, hero.craftTimer - dt);
            if (hero.craftTimer <= 0.0f) {
                hero.isCrafting = false;
                hero.currentAmmo = hero.maxAmmo;
            }
        }

        const AnimState nextState =
            (hero.attackAnimTimer > 0.0f || hero.activeTimer > 0.0f || hero.scaleX > 1.05f)
                ? AnimState::Attack
                : AnimState::Idle;
        AdvanceAnimation(hero.animState, hero.frameIndex, hero.frameTimer, nextState, dt, kHeroFrameDuration);
    }
}

bool HeroManager::CanActivate(HeroType type) const {
    const Hero& hero = GetHero(type);
    if (hero.maxAmmo > 0) {
        return !hero.isCrafting && hero.currentAmmo > 0 && hero.currentCooldown <= 0.0f;
    }
    return hero.currentCooldown <= 0.0f;
}

bool HeroManager::TryActivate(HeroType type, bool triggeredFromHudClick, Vector2 mousePosition,
                              const std::vector<Zombie>& zombies, std::vector<Projectile>& projectiles) {
    Hero& hero = heroes_[static_cast<std::size_t>(type)];
    if (!CanActivate(type)) {
        return false;
    }

    switch (type) {
    case HeroType::Grenadier: {
        std::optional<Vector2> targetPos;
        if (!triggeredFromHudClick && CheckCollisionPointRec(mousePosition, Config::LawnBounds)) {
            targetPos = mousePosition;
        } else {
            targetPos = FindDensestZombieCluster(zombies, kGrenadierBlastRadius);
        }

        if (!targetPos.has_value()) {
            return false;
        }

        projectiles.push_back(
            CreateHeroGrenade(hero.housePosition, *targetPos, kGrenadierDamage, kGrenadierBlastRadius));
        --hero.currentAmmo;
        if (hero.currentAmmo <= 0) {
            hero.currentAmmo = 0;
            hero.isCrafting = true;
            hero.craftTimer = hero.craftDuration;
            hero.currentCooldown = 0.0f;
        } else {
            hero.currentCooldown = hero.cooldownDuration;
        }
        hero.scaleX = 1.25f;
        hero.scaleY = 0.78f;
        hero.attackAnimTimer = 0.35f;
        return true;
    }

    case HeroType::Archer: {
        const Zombie* target = FindHighestHpZombie(zombies);
        if (target == nullptr) {
            return false;
        }

        projectiles.push_back(CreateHeroArrow(hero.housePosition, target->position, target->id, kArcherDamage));
        --hero.currentAmmo;
        if (hero.currentAmmo <= 0) {
            hero.currentAmmo = 0;
            hero.isCrafting = true;
            hero.craftTimer = hero.craftDuration;
            hero.currentCooldown = 0.0f;
        } else {
            hero.currentCooldown = hero.cooldownDuration;
        }
        hero.scaleX = 1.25f;
        hero.scaleY = 0.78f;
        hero.attackAnimTimer = 0.35f;
        return true;
    }

    case HeroType::Defender:
        hero.activeTimer = hero.activeDuration;
        hero.currentCooldown = hero.cooldownDuration;
        hero.scaleX = 1.25f;
        hero.scaleY = 0.78f;
        hero.attackAnimTimer = 0.35f;
        return true;

    case HeroType::Count:
        break;
    }

    return false;
}

const std::array<Hero, HeroTypeCount>& HeroManager::GetHeroes() const {
    return heroes_;
}

const Hero& HeroManager::GetHero(HeroType type) const {
    const auto index = static_cast<std::size_t>(type);
    if (index < heroes_.size()) {
        return heroes_[index];
    }
    return heroes_[0];
}

bool HeroManager::IsWallShieldActive() const {
    return GetHero(HeroType::Defender).activeTimer > 0.0f;
}

float HeroManager::GetWallShieldRemaining() const {
    return GetHero(HeroType::Defender).activeTimer;
}

float HeroManager::GetWallShieldDuration() const {
    return GetHero(HeroType::Defender).activeDuration;
}

void HeroManager::DrawHouseHeroes(const AssetManager& assets, float timeSeconds) const {
    constexpr float spotRadius = 42.0f;
    const Font& uiFont = assets.GetUiFont();

    for (std::size_t i = 0; i < heroes_.size(); ++i) {
        const Hero& hero = heroes_[i];
        const Vector2 pos = hero.housePosition;
        const bool isActive = hero.activeTimer > 0.0f;
        const bool isAmmoHero = hero.maxAmmo > 0;
        const bool isCrafting = isAmmoHero && hero.isCrafting;
        const bool isReady = isAmmoHero ? (!isCrafting && hero.currentAmmo > 0 && hero.currentCooldown <= 0.0f)
                                        : (hero.currentCooldown <= 0.0f);
        const bool hasUsableState = isAmmoHero ? (!isCrafting && hero.currentAmmo > 0) : isReady;

        // Wooden balcony/platform beneath hero
        const Rectangle deck{pos.x - 48.0f, pos.y + spotRadius - 6.0f, 96.0f, 10.0f};
        DrawRectangleRec(deck, Color{58, 44, 34, 255});
        DrawRectangleLinesEx(deck, 1.5f, Color{92, 72, 56, 255});

        Color ringBorder = Config::ColorHeroSpotBorder;
        if (isActive) {
            ringBorder = Config::ColorShieldBarrier;
            DrawCircleV(pos, spotRadius + 6.0f, Config::ColorShieldBarrierFill);
            DrawCircleLines(static_cast<int>(pos.x), static_cast<int>(pos.y), spotRadius + 6.0f,
                            Config::ColorShieldBarrier);
        } else if (hasUsableState) {
            ringBorder = Config::ColorHeroReadyBorder;
        }

        DrawCircleV(pos, spotRadius, Color{22, 20, 20, 145});
        DrawCircleLines(static_cast<int>(pos.x), static_cast<int>(pos.y), spotRadius, ringBorder);

        // Soft contact shadow on the balcony deck
        DrawContactShadow(assets, Vector2{pos.x, pos.y + spotRadius - 8.0f}, 29.0f * hero.scaleX, 10.0f, 150);

        // Idle breathing bobbing + squash-and-stretch on Hero sprite
        const float breath = std::sin(timeSeconds * 2.6f + static_cast<float>(i) * 1.5f);
        const SpriteSheet& sprite = assets.GetHeroSprite(hero.type);
        const float spriteSize = spotRadius * 2.15f;
        const Rectangle dst{pos.x, pos.y - breath * 1.6f, spriteSize * hero.scaleX,
                            spriteSize * (1.0f - breath * 0.025f) * hero.scaleY};
        const Vector2 origin{dst.width * 0.5f, dst.height * 0.5f};

        const Color spriteTint = (hasUsableState || isActive) ? WHITE : Color{165, 165, 172, 255};
        DrawEntitySprite(sprite, hero.animState, hero.frameIndex, dst, origin, 0.0f, spriteTint);

        const float hotkeyWidth = MeasureUiTextWidth(uiFont, hero.hotkeyLabel, 13.0f);
        DrawUiText(uiFont, hero.hotkeyLabel, pos.x - spotRadius - hotkeyWidth - 4.0f, pos.y - 8.0f, 13.0f,
                   hasUsableState ? Config::ColorHeroReadyBorder : Config::ColorTextMuted);

        const float nameWidth = MeasureUiTextWidth(uiFont, hero.name, 14.0f);
        DrawUiText(uiFont, hero.name, pos.x - nameWidth * 0.5f, pos.y + spotRadius + 6.0f, 14.0f,
                   Config::ColorTextPrimary);

        char statusText[24];
        Color statusColor = Config::ColorTextMuted;
        if (isActive) {
            std::snprintf(statusText, sizeof(statusText), "SHIELD %.1fs", hero.activeTimer);
            statusColor = Config::ColorShieldBarrier;
        } else if (isCrafting) {
            std::snprintf(statusText, sizeof(statusText), "CRAFTING...");
            statusColor = Config::ColorAccentAmber;
        } else if (isAmmoHero) {
            std::snprintf(statusText, sizeof(statusText), "%d/%d", hero.currentAmmo, hero.maxAmmo);
            statusColor = Config::ColorHeroReadyText;
        } else if (isReady) {
            std::snprintf(statusText, sizeof(statusText), "READY");
            statusColor = Config::ColorHeroReadyText;
        } else {
            std::snprintf(statusText, sizeof(statusText), "%.0fs", hero.currentCooldown);
            statusColor = Config::ColorAccentAmber;
        }

        const float statusWidth = MeasureUiTextWidth(uiFont, statusText, 12.0f);
        DrawUiText(uiFont, statusText, pos.x - statusWidth * 0.5f, pos.y + spotRadius + 22.0f, 12.0f, statusColor);

        if (isAmmoHero && !isCrafting) {
            // Draw ammo pips cleanly below status
            constexpr float pipR = 3.5f;
            constexpr float pipGap = 11.0f;
            const float totalW = static_cast<float>(hero.maxAmmo - 1) * pipGap;
            const float startX = pos.x - totalW * 0.5f;
            const float pipY = pos.y + spotRadius + 40.0f;
            const Color filledCol =
                (hero.type == HeroType::Grenadier) ? Color{255, 168, 62, 255} : Color{255, 224, 96, 255};
            for (int p = 0; p < hero.maxAmmo; ++p) {
                const float px = startX + static_cast<float>(p) * pipGap;
                if (p < hero.currentAmmo) {
                    DrawCircleV(Vector2{px, pipY}, pipR, filledCol);
                } else {
                    DrawCircleLines(static_cast<int>(px), static_cast<int>(pipY), pipR, Color{102, 94, 86, 200});
                }
            }
        } else if (isCrafting || isActive || !isReady) {
            constexpr float barWidth = 78.0f;
            constexpr float barHeight = 4.0f;
            const float barX = pos.x - barWidth * 0.5f;
            const float barY = pos.y + spotRadius + 38.0f;

            float ratio = 0.0f;
            if (isActive && hero.activeDuration > 0.0f) {
                ratio = std::clamp(hero.activeTimer / hero.activeDuration, 0.0f, 1.0f);
            } else if (isCrafting && hero.craftDuration > 0.0f) {
                ratio = 1.0f - std::clamp(hero.craftTimer / hero.craftDuration, 0.0f, 1.0f);
            } else if (hero.cooldownDuration > 0.0f) {
                ratio = 1.0f - std::clamp(hero.currentCooldown / hero.cooldownDuration, 0.0f, 1.0f);
            }
            const Color barColor = isActive ? Config::ColorShieldBarrier : Config::ColorAccentAmber;

            DrawRectangle(static_cast<int>(barX), static_cast<int>(barY), static_cast<int>(barWidth),
                          static_cast<int>(barHeight), Config::ColorWallHpBg);
            DrawRectangle(static_cast<int>(barX), static_cast<int>(barY), static_cast<int>(barWidth * ratio),
                          static_cast<int>(barHeight), barColor);
        }
    }
}

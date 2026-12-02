#include "Zombie.h"
#include "Assets.h"
#include "Config.h"
#include "Plant.h"
#include "Projectile.h"
#include "Vec2Math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

namespace {

constexpr std::size_t kZombieTypeCount = static_cast<std::size_t>(ZombieType::Count);

constexpr std::array<ZombieDefinition, kZombieTypeCount> kZombieDefinitions{{
    {
        ZombieType::Villager,
        "Villager",
        "VL",
        20.0f,
        120.0f,
        38.0f,
        20.0f,
        1.0f,
        0.0f,
        15,
        Color{112, 98, 84, 255},
        Color{168, 148, 130, 255},
    },
    {
        ZombieType::AxeThrower,
        "AxeThrower",
        "AX",
        20.0f,
        140.0f,
        35.0f,
        18.0f,
        2.0f,
        260.0f,
        25,
        Color{146, 76, 62, 255},
        Color{210, 118, 96, 255},
    },
    {
        ZombieType::Chainsaw,
        "Chainsaw",
        "CS",
        28.0f,
        550.0f,
        22.0f,
        60.0f,
        1.1f,
        0.0f,
        50,
        Color{132, 36, 44, 255},
        Color{216, 72, 78, 255},
    },
}};

} // namespace

const ZombieDefinition& GetZombieDefinition(ZombieType type) {
    const auto index = static_cast<std::size_t>(type);
    if (index < kZombieDefinitions.size()) {
        return kZombieDefinitions[index];
    }
    return kZombieDefinitions[0];
}

Zombie CreateZombie(ZombieType type, Vector2 position) {
    const ZombieDefinition& def = GetZombieDefinition(type);
    Zombie zombie;
    zombie.type = def.type;
    zombie.position = position;
    zombie.radius = def.radius;
    zombie.hp = def.maxHp;
    zombie.maxHp = def.maxHp;
    zombie.baseSpeed = def.baseSpeed;
    zombie.animPhase = static_cast<float>(GetRandomValue(0, 628)) * 0.01f;
    zombie.attackDamage = def.attackDamage;
    zombie.attackCooldown = def.attackCooldown;
    zombie.attackTimer = 0.0f;
    zombie.attackRange = def.attackRange;
    zombie.waterReward = def.waterReward;
    zombie.alive = true;
    return zombie;
}

float GetZombieEffectiveSpeed(const Zombie& zombie) {
    if (zombie.slowTimer > 0.0f) {
        return zombie.baseSpeed * zombie.slowFactor;
    }
    return zombie.baseSpeed;
}

void ApplyZombieDamage(Zombie& zombie, float damage) {
    if (!zombie.alive || damage <= 0.0f) {
        return;
    }
    zombie.hp -= damage;
    zombie.hitFlashTimer = 0.08f;
    if (zombie.hp <= 0.0f) {
        zombie.hp = 0.0f;
        zombie.alive = false;
    }
}

void ApplyZombieSlow(Zombie& zombie, float duration, float slowFactor) {
    if (!zombie.alive || duration <= 0.0f) {
        return;
    }
    zombie.slowTimer = std::max(zombie.slowTimer, duration);
    zombie.slowFactor = std::min(zombie.slowFactor, slowFactor);
}

void UpdateZombie(Zombie& zombie, float dt, std::vector<Plant>& plants, std::vector<Projectile>& projectiles,
                  float& wallHp, bool wallShieldActive, std::vector<WallHitEvent>& wallHits) {
    if (!zombie.alive) {
        return;
    }

    if (zombie.hitFlashTimer > 0.0f) {
        zombie.hitFlashTimer = std::max(0.0f, zombie.hitFlashTimer - dt);
    }

    if (zombie.strikeAnimTimer > 0.0f) {
        zombie.strikeAnimTimer = std::max(0.0f, zombie.strikeAnimTimer - dt);
    }

    if (zombie.slowTimer > 0.0f) {
        zombie.slowTimer = std::max(0.0f, zombie.slowTimer - dt);
        if (zombie.slowTimer <= 0.0f) {
            zombie.slowFactor = 1.0f;
        }
    }

    if (zombie.attackTimer > 0.0f) {
        zombie.attackTimer = std::max(0.0f, zombie.attackTimer - dt);
    }

    const float animRate = (zombie.slowTimer > 0.0f) ? 3.5f : 7.0f;
    zombie.animPhase += dt * animRate;

    AnimState nextState = AnimState::Walk;
    bool actionHandled = false;

    // Ranged behavior for Axe Thrower
    if (zombie.type == ZombieType::AxeThrower) {
        float bestDistance = std::numeric_limits<float>::max();
        Vector2 bestTarget{Config::WallRightEdge, zombie.position.y};

        const float wallDist = std::max(0.0f, zombie.position.x - Config::WallRightEdge);
        if (wallDist < bestDistance) {
            bestDistance = wallDist;
            bestTarget = Vector2{Config::WallRightEdge, zombie.position.y};
        }

        for (const Plant& plant : plants) {
            if (!plant.alive) {
                continue;
            }
            const float dist = Vec2::Distance(zombie.position, plant.position);
            if (dist < bestDistance) {
                bestDistance = dist;
                bestTarget = plant.position;
            }
        }

        if (bestDistance <= zombie.attackRange) {
            if (zombie.attackTimer <= 0.0f) {
                projectiles.push_back(CreateThrownAxe(zombie.position, bestTarget, zombie.attackDamage));
                zombie.attackTimer = zombie.attackCooldown;
                zombie.strikeAnimTimer = 0.24f;
            }
            nextState = (zombie.strikeAnimTimer > 0.0f) ? AnimState::Attack : AnimState::Idle;
            actionHandled = true;
        }
    }

    // Melee collision against Plants
    if (!actionHandled) {
        Plant* blockingPlant = nullptr;
        for (Plant& plant : plants) {
            if (!plant.alive) {
                continue;
            }
            if (CheckCollisionCircles(zombie.position, zombie.radius, plant.position, plant.radius)) {
                blockingPlant = &plant;
                break;
            }
        }

        if (blockingPlant != nullptr) {
            if (zombie.attackTimer <= 0.0f) {
                blockingPlant->hp -= zombie.attackDamage;
                if (blockingPlant->hp <= 0.0f) {
                    blockingPlant->hp = 0.0f;
                    blockingPlant->alive = false;
                }
                zombie.attackTimer = zombie.attackCooldown;
                zombie.strikeAnimTimer = 0.24f;
            }
            nextState = AnimState::Attack;
            actionHandled = true;
        }
    }

    // Melee collision against the Defensive Wall's right edge
    if (!actionHandled && zombie.position.x - zombie.radius <= Config::WallRightEdge) {
        zombie.position.x = Config::WallRightEdge + zombie.radius;
        if (zombie.attackTimer <= 0.0f) {
            if (!wallShieldActive) {
                wallHp = std::max(0.0f, wallHp - zombie.attackDamage);
            }
            wallHits.push_back(WallHitEvent{
                Vector2{Config::WallRightEdge, zombie.position.y},
                zombie.type == ZombieType::Chainsaw,
            });
            zombie.attackTimer = zombie.attackCooldown;
            zombie.strikeAnimTimer = 0.24f;
        }
        nextState = AnimState::Attack;
        actionHandled = true;
    }

    // Advance left toward the Wall with subtle limp surge
    if (!actionHandled) {
        const float limpFactor = 0.85f + 0.30f * std::max(0.0f, std::sin(zombie.animPhase));
        zombie.position.x -= GetZombieEffectiveSpeed(zombie) * limpFactor * dt;
        if (zombie.position.x - zombie.radius < Config::WallRightEdge) {
            zombie.position.x = Config::WallRightEdge + zombie.radius;
        }
        nextState = (zombie.strikeAnimTimer > 0.0f) ? AnimState::Attack : AnimState::Walk;
    }

    const float animDt = (zombie.slowTimer > 0.0f) ? dt * 0.5f : dt;
    constexpr float kZombieFrameDuration = 0.11f;
    AdvanceAnimation(zombie.animState, zombie.frameIndex, zombie.frameTimer, nextState, animDt, kZombieFrameDuration);
}

void DrawZombie(const Zombie& zombie, const AssetManager& assets) {
    if (!zombie.alive) {
        return;
    }

    const bool isSlowed = zombie.slowTimer > 0.0f;
    const float shambleBob = -std::abs(std::sin(zombie.animPhase)) * 3.5f;
    const float shambleTilt = std::sin(zombie.animPhase) * (zombie.type == ZombieType::Chainsaw ? 4.5f : 7.5f);

    float strikeLeanX = 0.0f;
    float strikeTilt = 0.0f;
    if (zombie.strikeAnimTimer > 0.0f) {
        const float strikePulse = std::sin((1.0f - zombie.strikeAnimTimer / 0.24f) * 3.14159f);
        strikeLeanX = -strikePulse * 8.0f;
        strikeTilt = -strikePulse * 14.0f;
    }

    // Soft radial ground contact shadow
    DrawContactShadow(assets, Vector2{zombie.position.x + strikeLeanX * 0.5f, zombie.position.y + zombie.radius * 0.78f},
                      zombie.radius * 0.96f, zombie.radius * 0.42f, 155);

    if (zombie.isBoss) {
        const Vector2 bossRingCenter{zombie.position.x + strikeLeanX * 0.4f,
                                     zombie.position.y + zombie.radius * 0.68f};
        DrawAdditiveGlow(assets, bossRingCenter, zombie.radius * 1.65f, Color{220, 44, 42, 130});
        DrawEllipseLines(static_cast<int>(bossRingCenter.x), static_cast<int>(bossRingCenter.y),
                         zombie.radius * 1.15f, zombie.radius * 0.48f, Color{232, 46, 52, 225});
        DrawEllipseLines(static_cast<int>(bossRingCenter.x), static_cast<int>(bossRingCenter.y),
                         zombie.radius * 0.96f, zombie.radius * 0.38f, Color{244, 188, 66, 220});
    }

    const SpriteSheet& sprite = assets.GetZombieSprite(zombie.type);
    const float spriteSize = zombie.radius * (zombie.isBoss ? 2.75f : 2.55f);
    const Rectangle dst{zombie.position.x + strikeLeanX, zombie.position.y + shambleBob, spriteSize, spriteSize};
    const Vector2 origin{spriteSize * 0.5f, spriteSize * 0.5f};

    const Color tint = isSlowed ? Color{130, 212, 255, 255} : WHITE;
    const bool flashing = zombie.hitFlashTimer > 0.0f && assets.HasHitFlashShader();

    if (flashing) {
        BeginShaderMode(assets.GetHitFlashShader());
    }
    DrawEntitySprite(sprite, zombie.animState, zombie.frameIndex, dst, origin, shambleTilt + strikeTilt, tint);
    if (flashing) {
        EndShaderMode();
    }

    // HP bar above zombie
    const float barWidth = zombie.isBoss ? zombie.radius * 2.65f : zombie.radius * 2.0f;
    const float barHeight = zombie.isBoss ? 7.0f : 5.0f;
    const float barX = zombie.position.x - barWidth * 0.5f;
    const float barY = zombie.position.y - zombie.radius - (zombie.isBoss ? 17.0f : 13.0f);
    const float hpRatio = (zombie.maxHp > 0.0f) ? std::clamp(zombie.hp / zombie.maxHp, 0.0f, 1.0f) : 0.0f;

    DrawRectangle(static_cast<int>(barX), static_cast<int>(barY), static_cast<int>(barWidth),
                  static_cast<int>(barHeight), Config::ColorWallHpBg);
    DrawRectangle(static_cast<int>(barX), static_cast<int>(barY), static_cast<int>(barWidth * hpRatio),
                  static_cast<int>(barHeight),
                  zombie.isBoss ? Color{216, 38, 44, 255} : Config::ColorWallHpFill);
    DrawRectangleLines(static_cast<int>(barX), static_cast<int>(barY), static_cast<int>(barWidth),
                       static_cast<int>(barHeight),
                       zombie.isBoss ? Color{236, 178, 66, 235} : Config::ColorHudBorder);

    if (zombie.isBoss) {
        const char* bossTag = "BOSS";
        constexpr float tagFontSize = 12.0f;
        const Font& uiFont = assets.GetUiFont();
        const float tagW = MeasureUiTextWidth(uiFont, bossTag, tagFontSize);
        const float tagBoxW = tagW + 10.0f;
        const float tagBoxX = zombie.position.x - tagBoxW * 0.5f;
        const float tagBoxY = barY - 17.0f;
        DrawRectangle(static_cast<int>(tagBoxX), static_cast<int>(tagBoxY), static_cast<int>(tagBoxW), 14,
                      Color{36, 10, 12, 230});
        DrawRectangleLines(static_cast<int>(tagBoxX), static_cast<int>(tagBoxY), static_cast<int>(tagBoxW), 14,
                           Color{236, 178, 66, 235});
        DrawUiText(uiFont, bossTag, zombie.position.x - tagW * 0.5f, tagBoxY + 1.0f, tagFontSize,
                   Color{255, 212, 88, 255});
    }
}

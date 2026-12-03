#include "Plant.h"
#include "Assets.h"
#include "Config.h"
#include "Projectile.h"
#include "Vec2Math.h"
#include "Zombie.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace {

constexpr std::array<PlantDefinition, PlantTypeCount> kPlantDefinitions{{
    {
        PlantType::Eggplant,
        "Eggplant",
        "EG",
        "[Q]",
        KEY_Q,
        50,
        120.0f,
        Config::DefaultPlantRadius,
        450.0f,
        0.9f,
        28.0f,
        0.0f,
        0.0f,
        0.0f,
        Color{104, 62, 136, 255},
        Color{164, 114, 204, 255},
    },
    {
        PlantType::Cabbage,
        "Cabbage",
        "CB",
        "[W]",
        KEY_W,
        40,
        420.0f,
        Config::DefaultPlantRadius,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        Color{66, 128, 72, 255},
        Color{116, 186, 122, 255},
    },
    {
        PlantType::Cucumber,
        "Cucumber",
        "CU",
        "[E]",
        KEY_E,
        60,
        130.0f,
        Config::DefaultPlantRadius,
        240.0f,
        1.0f,
        6.0f,
        0.0f,
        0.0f,
        0.0f,
        Color{46, 146, 124, 255},
        Color{92, 204, 178, 255},
    },
    {
        PlantType::PotatoMine,
        "PotatoMine",
        "PM",
        "[R]",
        KEY_R,
        75,
        100.0f,
        Config::DefaultPlantRadius,
        0.0f,
        0.0f,
        300.0f,
        2.5f,
        42.0f,
        95.0f,
        Color{148, 108, 62, 255},
        Color{212, 162, 102, 255},
    },
}};

} // namespace

const std::array<PlantDefinition, PlantTypeCount>& GetAllPlantDefinitions() {
    return kPlantDefinitions;
}

const PlantDefinition& GetPlantDefinition(PlantType type) {
    const auto index = static_cast<std::size_t>(type);
    if (index < kPlantDefinitions.size()) {
        return kPlantDefinitions[index];
    }
    return kPlantDefinitions[0];
}

Plant CreatePlant(PlantType type, Vector2 position) {
    const PlantDefinition& def = GetPlantDefinition(type);
    Plant plant;
    plant.type = def.type;
    plant.position = position;
    plant.radius = def.radius;
    plant.hp = def.maxHp;
    plant.maxHp = def.maxHp;
    plant.cost = def.cost;
    plant.range = def.range;
    plant.fireCooldown = def.fireCooldown;
    plant.fireTimer = 0.0f;
    plant.damage = def.damage;
    plant.armDuration = def.armDuration;
    plant.armTimer = def.armDuration;
    plant.triggerRadius = def.triggerRadius;
    plant.blastRadius = def.blastRadius;
    plant.armed = (def.type != PlantType::PotatoMine);
    plant.alive = true;
    return plant;
}

void UpdatePlant(Plant& plant, float dt, std::vector<Zombie>& zombies, std::vector<Projectile>& projectiles,
                 std::vector<ExplosionEffect>& effects) {
    if (!plant.alive) {
        return;
    }

    const float springDecay = std::min(1.0f, dt * 11.0f);
    plant.scaleX += (1.0f - plant.scaleX) * springDecay;
    plant.scaleY += (1.0f - plant.scaleY) * springDecay;

    if (plant.fireTimer > 0.0f) {
        plant.fireTimer = std::max(0.0f, plant.fireTimer - dt);
    }

    if (plant.attackAnimTimer > 0.0f) {
        plant.attackAnimTimer = std::max(0.0f, plant.attackAnimTimer - dt);
    }

    switch (plant.type) {
    case PlantType::Eggplant: {
        if (plant.fireTimer > 0.0f) {
            break;
        }
        const Zombie* nearest = nullptr;
        float nearestDist = std::numeric_limits<float>::max();
        for (const Zombie& zombie : zombies) {
            if (!zombie.alive) {
                continue;
            }
            const float dist = Vec2::Distance(plant.position, zombie.position);
            if (dist <= plant.range && dist < nearestDist) {
                nearestDist = dist;
                nearest = &zombie;
            }
        }
        if (nearest != nullptr) {
            projectiles.push_back(CreateEggplantShot(plant.position, nearest->position, plant.damage));
            plant.fireTimer = plant.fireCooldown;
            plant.scaleX = 1.25f;
            plant.scaleY = 0.78f;
            plant.attackAnimTimer = 0.25f;
        }
        break;
    }

    case PlantType::Cabbage:
        // Tank/Blocker: passive defense handled during zombie/axe collisions.
        break;

    case PlantType::Cucumber: {
        if (plant.fireTimer > 0.0f) {
            break;
        }
        const Zombie* nearestForward = nullptr;
        float nearestDist = std::numeric_limits<float>::max();
        for (const Zombie& zombie : zombies) {
            if (!zombie.alive) {
                continue;
            }
            if (zombie.position.x < plant.position.x - 16.0f) {
                continue;
            }
            const float dist = Vec2::Distance(plant.position, zombie.position);
            if (dist <= plant.range && dist < nearestDist) {
                nearestDist = dist;
                nearestForward = &zombie;
            }
        }
        if (nearestForward != nullptr) {
            const Vector2 baseDir =
                Vec2::SafeNormalize(Vec2::Sub(nearestForward->position, plant.position), Vector2{1.0f, 0.0f});

            constexpr float spreadRadians = 0.20f;
            projectiles.push_back(
                CreateCucumberDroplet(plant.position, Vec2::Rotate(baseDir, -spreadRadians), plant.range, plant.damage));
            projectiles.push_back(CreateCucumberDroplet(plant.position, baseDir, plant.range, plant.damage));
            projectiles.push_back(
                CreateCucumberDroplet(plant.position, Vec2::Rotate(baseDir, spreadRadians), plant.range, plant.damage));
            plant.fireTimer = plant.fireCooldown;
            plant.scaleX = 1.25f;
            plant.scaleY = 0.78f;
            plant.attackAnimTimer = 0.25f;
        }
        break;
    }

    case PlantType::PotatoMine: {
        if (!plant.armed) {
            plant.armTimer = std::max(0.0f, plant.armTimer - dt);
            if (plant.armTimer <= 0.0f) {
                plant.armed = true;
            }
            break;
        }

        bool triggered = false;
        for (const Zombie& zombie : zombies) {
            if (!zombie.alive) {
                continue;
            }
            if (CheckCollisionCircles(plant.position, plant.triggerRadius, zombie.position, zombie.radius)) {
                triggered = true;
                break;
            }
        }

        if (triggered) {
            for (Zombie& zombie : zombies) {
                if (!zombie.alive) {
                    continue;
                }
                if (CheckCollisionCircles(plant.position, plant.blastRadius, zombie.position, zombie.radius)) {
                    ApplyZombieDamage(zombie, plant.damage);
                }
            }
            effects.push_back(CreateExplosionEffect(plant.position, plant.blastRadius));
            plant.hp = 0.0f;
            plant.alive = false;
        }
        break;
    }

    case PlantType::Count:
        break;
    }

    if (plant.alive) {
        const AnimState nextState =
            (plant.attackAnimTimer > 0.0f || plant.scaleX > 1.05f) ? AnimState::Attack : AnimState::Idle;
        constexpr float kPlantFrameDuration = 0.12f;
        AdvanceAnimation(plant.animState, plant.frameIndex, plant.frameTimer, nextState, dt, kPlantFrameDuration);
    }
}

void DrawPlant(const Plant& plant, const AssetManager& assets, float timeSeconds) {
    if (!plant.alive) {
        return;
    }

    const float phase = plant.position.x * 0.045f + plant.position.y * 0.035f;
    const float breath = std::sin(timeSeconds * 3.4f + phase);

    // Soft radial ground contact shadow
    DrawContactShadow(assets, Vector2{plant.position.x, plant.position.y + plant.radius * 0.72f},
                      plant.radius * 0.94f * plant.scaleX, plant.radius * 0.42f, 150);

    const SpriteSheet& sprite = assets.GetPlantSprite(plant.type);
    const float drawWidth = plant.radius * 2.55f * (1.0f + breath * 0.035f) * plant.scaleX;
    const float drawHeight = plant.radius * 2.55f * (1.0f - breath * 0.045f) * plant.scaleY;
    const float bobOffsetY = -breath * 1.5f;

    const Rectangle dst{plant.position.x, plant.position.y + bobOffsetY, drawWidth, drawHeight};
    const Vector2 origin{drawWidth * 0.5f, drawHeight * 0.5f};

    Color tint = WHITE;
    if (plant.type == PlantType::PotatoMine && !plant.armed) {
        tint = Color{176, 162, 148, 255};
    }

    DrawEntitySprite(sprite, plant.animState, plant.frameIndex, dst, origin, 0.0f, tint);

    // Visual armed/arming indicator for PotatoMine
    if (plant.type == PlantType::PotatoMine) {
        if (plant.armed) {
            const float pulse = 0.5f + 0.5f * std::sin(timeSeconds * 9.0f);
            const Color beaconColor = (pulse > 0.5f) ? Color{255, 78, 52, 255} : Color{255, 198, 76, 255};
            const Vector2 fusePos{plant.position.x, plant.position.y - plant.radius * 0.85f + bobOffsetY};
            DrawCircleV(fusePos, 7.0f, Color{255, 118, 42, 90});
            DrawCircleV(fusePos, 3.8f, beaconColor);
            DrawCircleLines(static_cast<int>(plant.position.x), static_cast<int>(plant.position.y),
                            plant.triggerRadius, Color{255, 110, 74, 48});
        } else {
            const float armProgress =
                (plant.armDuration > 0.0f) ? 1.0f - std::clamp(plant.armTimer / plant.armDuration, 0.0f, 1.0f) : 1.0f;
            const float barW = 34.0f;
            const float barX = plant.position.x - barW * 0.5f;
            const float barY = plant.position.y + plant.radius - 4.0f;
            DrawRectangle(static_cast<int>(barX), static_cast<int>(barY), static_cast<int>(barW), 4,
                          Config::ColorWallHpBg);
            DrawRectangle(static_cast<int>(barX), static_cast<int>(barY), static_cast<int>(barW * armProgress), 4,
                          Config::ColorAccentAmber);
        }
    }

    // Small HP bar above the plant
    constexpr float barWidth = 38.0f;
    constexpr float barHeight = 5.0f;
    const float barX = plant.position.x - barWidth * 0.5f;
    const float barY = plant.position.y - plant.radius - 13.0f;
    const float hpRatio = (plant.maxHp > 0.0f) ? std::clamp(plant.hp / plant.maxHp, 0.0f, 1.0f) : 0.0f;

    DrawRectangle(static_cast<int>(barX), static_cast<int>(barY), static_cast<int>(barWidth),
                  static_cast<int>(barHeight), Config::ColorWallHpBg);
    DrawRectangle(static_cast<int>(barX), static_cast<int>(barY), static_cast<int>(barWidth * hpRatio),
                  static_cast<int>(barHeight), Color{92, 186, 102, 255});
    DrawRectangleLines(static_cast<int>(barX), static_cast<int>(barY), static_cast<int>(barWidth),
                       static_cast<int>(barHeight), Config::ColorHudBorder);
}

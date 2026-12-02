#include "Projectile.h"
#include "Assets.h"
#include "Config.h"
#include "Vec2Math.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace {

void PushTrailPoint(Projectile& proj, Vector2 pos) {
    const std::size_t maxPts = proj.trail.size();
    const std::size_t count = std::min<std::size_t>(proj.trailCount, maxPts - 1);
    for (std::size_t i = count; i > 0; --i) {
        proj.trail[i] = proj.trail[i - 1];
    }
    proj.trail[0] = pos;
    if (proj.trailCount < maxPts) {
        ++proj.trailCount;
    }
}

void DrawTrail(const Projectile& proj, Color trailColor, float startThickness, float coreGlowRadius) {
    if (proj.trailCount < 2) {
        return;
    }

    for (std::size_t i = 0; i + 1 < proj.trailCount; ++i) {
        const float t = 1.0f - static_cast<float>(i) / static_cast<float>(proj.trailCount);
        const unsigned char alpha = static_cast<unsigned char>(static_cast<float>(trailColor.a) * t * t);
        const float thick = std::max(1.0f, startThickness * t);
        DrawLineEx(proj.trail[i], proj.trail[i + 1], thick,
                   Color{trailColor.r, trailColor.g, trailColor.b, alpha});
    }

    if (coreGlowRadius > 0.0f) {
        DrawCircleV(proj.position, coreGlowRadius, Color{trailColor.r, trailColor.g, trailColor.b, 75});
    }
}

} // namespace

Projectile CreateEggplantShot(Vector2 origin, Vector2 target, float damage) {
    constexpr float speed = 460.0f;
    const Vector2 dir = Vec2::SafeNormalize(Vec2::Sub(target, origin), Vector2{1.0f, 0.0f});

    Projectile proj;
    proj.type = ProjectileType::EggplantShot;
    proj.team = ProjectileTeam::Player;
    proj.position = origin;
    proj.velocity = Vec2::Scale(dir, speed);
    proj.radius = 5.5f;
    proj.damage = damage;
    proj.remainingRange = 540.0f;
    proj.trail[0] = origin;
    proj.trailCount = 1;
    proj.alive = true;
    return proj;
}

Projectile CreateCucumberDroplet(Vector2 origin, Vector2 direction, float range, float damage) {
    constexpr float speed = 300.0f;
    const Vector2 dir = Vec2::SafeNormalize(direction, Vector2{1.0f, 0.0f});

    Projectile proj;
    proj.type = ProjectileType::CucumberDroplet;
    proj.team = ProjectileTeam::Player;
    proj.position = origin;
    proj.velocity = Vec2::Scale(dir, speed);
    proj.radius = 6.0f;
    proj.damage = damage;
    proj.remainingRange = range;
    proj.slowDuration = 3.0f;
    proj.slowFactor = 0.5f;
    proj.trail[0] = origin;
    proj.trailCount = 1;
    proj.alive = true;
    return proj;
}

Projectile CreateThrownAxe(Vector2 origin, Vector2 target, float damage) {
    constexpr float speed = 270.0f;
    const Vector2 dir = Vec2::SafeNormalize(Vec2::Sub(target, origin), Vector2{-1.0f, 0.0f});

    Projectile proj;
    proj.type = ProjectileType::ThrownAxe;
    proj.team = ProjectileTeam::Enemy;
    proj.position = origin;
    proj.velocity = Vec2::Scale(dir, speed);
    proj.radius = 7.5f;
    proj.damage = damage;
    proj.remainingRange = 480.0f;
    proj.trail[0] = origin;
    proj.trailCount = 1;
    proj.alive = true;
    return proj;
}

Projectile CreateHeroGrenade(Vector2 origin, Vector2 target, float damage, float blastRadius) {
    const float distance = Vec2::Distance(origin, target);
    const float duration = std::clamp(distance / 620.0f, 0.40f, 0.95f);

    Projectile proj;
    proj.type = ProjectileType::HeroGrenade;
    proj.team = ProjectileTeam::Player;
    proj.position = origin;
    proj.startPosition = origin;
    proj.targetPosition = target;
    proj.flightElapsed = 0.0f;
    proj.flightDuration = duration;
    proj.arcHeight = 65.0f + distance * 0.08f;
    proj.radius = 8.0f;
    proj.damage = damage;
    proj.blastRadius = blastRadius;
    proj.trail[0] = origin;
    proj.trailCount = 1;
    proj.alive = true;
    return proj;
}

Projectile CreateHeroArrow(Vector2 origin, Vector2 target, std::uint32_t targetZombieId, float damage) {
    constexpr float speed = 1150.0f;
    const Vector2 dir = Vec2::SafeNormalize(Vec2::Sub(target, origin), Vector2{1.0f, 0.0f});

    Projectile proj;
    proj.type = ProjectileType::HeroArrow;
    proj.team = ProjectileTeam::Player;
    proj.position = origin;
    proj.velocity = Vec2::Scale(dir, speed);
    proj.radius = 7.0f;
    proj.damage = damage;
    proj.remainingRange = 1500.0f;
    proj.targetZombieId = targetZombieId;
    proj.trail[0] = origin;
    proj.trailCount = 1;
    proj.alive = true;
    return proj;
}

ExplosionEffect CreateExplosionEffect(Vector2 position, float maxRadius, float duration) {
    ExplosionEffect effect;
    effect.position = position;
    effect.maxRadius = maxRadius;
    effect.elapsed = 0.0f;
    effect.duration = duration;
    effect.alive = true;
    return effect;
}

void UpdateProjectileMotion(Projectile& projectile, float dt) {
    if (!projectile.alive) {
        return;
    }

    projectile.age += dt;
    PushTrailPoint(projectile, projectile.position);

    if (projectile.type == ProjectileType::HeroGrenade) {
        projectile.flightElapsed += dt;
        const float t = (projectile.flightDuration > 0.0f)
                            ? std::clamp(projectile.flightElapsed / projectile.flightDuration, 0.0f, 1.0f)
                            : 1.0f;
        const Vector2 groundPos{
            projectile.startPosition.x + (projectile.targetPosition.x - projectile.startPosition.x) * t,
            projectile.startPosition.y + (projectile.targetPosition.y - projectile.startPosition.y) * t,
        };
        const float arcOffsetY = -4.0f * projectile.arcHeight * t * (1.0f - t);
        projectile.position = Vector2{groundPos.x, groundPos.y + arcOffsetY};
        return;
    }

    const Vector2 delta = Vec2::Scale(projectile.velocity, dt);
    projectile.position = Vec2::Add(projectile.position, delta);

    if (projectile.remainingRange > 0.0f) {
        projectile.remainingRange -= Vec2::Length(delta);
        if (projectile.remainingRange <= 0.0f) {
            projectile.alive = false;
            return;
        }
    }

    if (projectile.type == ProjectileType::HeroArrow) {
        if (projectile.position.x > static_cast<float>(Config::ScreenWidth) + 60.0f ||
            projectile.position.x < 0.0f ||
            projectile.position.y < 0.0f ||
            projectile.position.y > static_cast<float>(Config::ScreenHeight)) {
            projectile.alive = false;
        }
        return;
    }

    if (projectile.position.x < Config::WallRightEdge - 20.0f ||
        projectile.position.x > static_cast<float>(Config::ScreenWidth) + 40.0f ||
        projectile.position.y < Config::LawnBounds.y - 20.0f ||
        projectile.position.y > Config::LawnBounds.y + Config::LawnBounds.height + 20.0f) {
        projectile.alive = false;
    }
}

void UpdateExplosionEffect(ExplosionEffect& effect, float dt) {
    if (!effect.alive) {
        return;
    }
    effect.elapsed += dt;
    if (effect.elapsed >= effect.duration) {
        effect.alive = false;
    }
}

void DrawProjectile(const Projectile& projectile) {
    if (!projectile.alive) {
        return;
    }

    switch (projectile.type) {
    case ProjectileType::EggplantShot:
        DrawTrail(projectile, Color{198, 124, 246, 200}, 6.0f, 11.0f);
        DrawCircleV(projectile.position, projectile.radius, Color{186, 108, 240, 255});
        DrawCircleV(projectile.position, projectile.radius * 0.5f, Color{242, 214, 255, 255});
        break;

    case ProjectileType::CucumberDroplet:
        DrawTrail(projectile, Color{88, 232, 216, 190}, 7.0f, 11.0f);
        DrawCircleV(projectile.position, projectile.radius, Color{78, 218, 208, 225});
        DrawCircleV(projectile.position, projectile.radius * 0.5f, Color{206, 252, 248, 245});
        break;

    case ProjectileType::ThrownAxe: {
        DrawTrail(projectile, Color{216, 112, 68, 160}, 5.5f, 0.0f);
        const float spinAngle = projectile.age * 14.0f;
        const Vector2 bladeA = Vec2::Rotate(Vector2{7.5f, 0.0f}, spinAngle);
        const Vector2 bladeB = Vec2::Rotate(Vector2{0.0f, 7.5f}, spinAngle);
        DrawCircleV(projectile.position, projectile.radius, Color{156, 72, 46, 240});
        DrawLineEx(Vec2::Sub(projectile.position, bladeA), Vec2::Add(projectile.position, bladeA), 3.0f,
                   Color{228, 232, 238, 255});
        DrawLineEx(Vec2::Sub(projectile.position, bladeB), Vec2::Add(projectile.position, bladeB), 3.0f,
                   Color{228, 232, 238, 255});
        break;
    }

    case ProjectileType::HeroGrenade: {
        DrawCircleLines(static_cast<int>(projectile.targetPosition.x), static_cast<int>(projectile.targetPosition.y),
                        projectile.blastRadius, Color{240, 140, 64, 85});
        DrawCircleLines(static_cast<int>(projectile.targetPosition.x), static_cast<int>(projectile.targetPosition.y),
                        16.0f, Color{250, 182, 92, 165});

        DrawTrail(projectile, Color{255, 164, 68, 210}, 7.0f, 14.0f);
        DrawCircleV(projectile.position, projectile.radius, Color{86, 114, 62, 255});
        DrawCircleLines(static_cast<int>(projectile.position.x), static_cast<int>(projectile.position.y),
                        projectile.radius, Color{245, 204, 112, 255});
        DrawCircleV(Vector2{projectile.position.x, projectile.position.y - projectile.radius}, 3.5f,
                    Color{255, 128, 52, 255});
        break;
    }

    case ProjectileType::HeroArrow: {
        DrawTrail(projectile, Color{255, 212, 92, 235}, 8.5f, 15.0f);
        const Vector2 dir = Vec2::SafeNormalize(projectile.velocity, Vector2{1.0f, 0.0f});
        const Vector2 tail = Vec2::Sub(projectile.position, Vec2::Scale(dir, 34.0f));
        const Vector2 tip = Vec2::Add(projectile.position, Vec2::Scale(dir, 12.0f));

        DrawLineEx(tail, tip, 4.5f, Color{255, 224, 118, 255});
        DrawCircleV(tip, 4.5f, Color{255, 250, 214, 255});
        break;
    }
    }
}

void DrawExplosionEffect(const ExplosionEffect& effect, const AssetManager& assets) {
    if (!effect.alive || effect.duration <= 0.0f) {
        return;
    }

    const float t = std::clamp(effect.elapsed / effect.duration, 0.0f, 1.0f);
    const float currentRadius = 22.0f + (effect.maxRadius - 22.0f) * t;
    const unsigned char fillAlpha = static_cast<unsigned char>(155.0f * (1.0f - t));
    const unsigned char ringAlpha = static_cast<unsigned char>(240.0f * (1.0f - t));

    BeginBlendMode(BLEND_ADDITIVE);
    DrawAdditiveGlow(assets, effect.position, effect.maxRadius * (1.15f + t * 0.45f),
                     Color{255, 148, 48, static_cast<unsigned char>(195.0f * (1.0f - t))});
    EndBlendMode();

    DrawCircleV(effect.position, currentRadius, Color{236, 112, 42, fillAlpha});
    DrawCircleLines(static_cast<int>(effect.position.x), static_cast<int>(effect.position.y), currentRadius,
                    Color{255, 82, 48, ringAlpha});
    DrawCircleLines(static_cast<int>(effect.position.x), static_cast<int>(effect.position.y), currentRadius * 0.72f,
                    Color{255, 212, 96, ringAlpha});
}

#include "Particles.h"
#include "Assets.h"
#include "Config.h"
#include "Vec2Math.h"

#include <algorithm>
#include <cmath>

namespace {

float RandomFloat(float minVal, float maxVal) {
    const int r = GetRandomValue(0, 10000);
    const float t = static_cast<float>(r) / 10000.0f;
    return minVal + (maxVal - minVal) * t;
}

} // namespace

void CameraShake::Trigger(float newIntensity, float newDuration) {
    if (newIntensity >= intensity * (timer > 0.0f && duration > 0.0f ? timer / duration : 0.0f)) {
        intensity = newIntensity;
        duration = newDuration;
        timer = newDuration;
    }
}

void CameraShake::Update(float dt) {
    if (timer > 0.0f) {
        timer = std::max(0.0f, timer - dt);
        if (timer <= 0.0f) {
            intensity = 0.0f;
            duration = 0.0f;
        }
    }
}

void CameraShake::Reset() {
    intensity = 0.0f;
    duration = 0.0f;
    timer = 0.0f;
}

Vector2 CameraShake::GetOffset() const {
    if (timer <= 0.0f || duration <= 0.0f) {
        return Vector2{0.0f, 0.0f};
    }
    const float damping = timer / duration;
    const float amp = intensity * damping;
    return Vector2{RandomFloat(-amp, amp), RandomFloat(-amp, amp)};
}

void ParticleSystem::Init() {
    particles_.clear();
    particles_.reserve(512);

    floatingTexts_.clear();
    floatingTexts_.reserve(64);

    motes_.clear();
    motes_.reserve(36);
    for (int i = 0; i < 36; ++i) {
        AmbientMote mote;
        mote.position = Vector2{
            RandomFloat(Config::LawnBounds.x, static_cast<float>(Config::ScreenWidth)),
            RandomFloat(Config::LawnBounds.y, Config::LawnBounds.y + Config::LawnBounds.height),
        };
        mote.velocity = Vector2{RandomFloat(-18.0f, -6.0f), RandomFloat(-5.0f, 5.0f)};
        mote.radius = RandomFloat(1.5f, 3.5f);
        mote.phase = RandomFloat(0.0f, 6.28f);
        mote.baseAlpha = static_cast<unsigned char>(GetRandomValue(22, 54));
        motes_.push_back(mote);
    }
}

void ParticleSystem::Clear() {
    particles_.clear();
    floatingTexts_.clear();
}

void ParticleSystem::Update(float dt) {
    for (AmbientMote& mote : motes_) {
        mote.phase += dt * 1.4f;
        mote.position.x += mote.velocity.x * dt;
        mote.position.y += (mote.velocity.y + std::sin(mote.phase) * 6.0f) * dt;

        if (mote.position.x < Config::HouseBounds.width) {
            mote.position.x = static_cast<float>(Config::ScreenWidth) + 8.0f;
        }
        if (mote.position.y < Config::LawnBounds.y) {
            mote.position.y = Config::LawnBounds.y + Config::LawnBounds.height;
        } else if (mote.position.y > Config::LawnBounds.y + Config::LawnBounds.height) {
            mote.position.y = Config::LawnBounds.y;
        }
    }

    for (Particle& p : particles_) {
        if (!p.alive) {
            continue;
        }
        p.elapsed += dt;
        if (p.elapsed >= p.lifetime) {
            p.alive = false;
            continue;
        }
        const float damping = std::max(0.0f, 1.0f - p.drag * dt);
        p.velocity = Vec2::Scale(p.velocity, damping);
        p.position = Vec2::Add(p.position, Vec2::Scale(p.velocity, dt));
    }

    for (FloatingText& ft : floatingTexts_) {
        if (!ft.alive) {
            continue;
        }
        ft.elapsed += dt;
        if (ft.elapsed >= ft.lifetime) {
            ft.alive = false;
            continue;
        }
        ft.position = Vec2::Add(ft.position, Vec2::Scale(ft.velocity, dt));
        ft.velocity.y *= std::max(0.0f, 1.0f - 1.5f * dt);
    }

    particles_.erase(std::remove_if(particles_.begin(), particles_.end(), [](const Particle& p) { return !p.alive; }),
                     particles_.end());
    floatingTexts_.erase(
        std::remove_if(floatingTexts_.begin(), floatingTexts_.end(), [](const FloatingText& ft) { return !ft.alive; }),
        floatingTexts_.end());
}

void ParticleSystem::Draw(const AssetManager& assets) const {
    for (const AmbientMote& mote : motes_) {
        const float pulse = 0.65f + 0.35f * std::sin(mote.phase);
        const Color col{190, 206, 198, static_cast<unsigned char>(static_cast<float>(mote.baseAlpha) * pulse)};
        DrawCircleV(mote.position, mote.radius, col);
    }

    for (const Particle& p : particles_) {
        if (!p.alive || p.lifetime <= 0.0f || p.additive) {
            continue;
        }
        const float t = std::clamp(p.elapsed / p.lifetime, 0.0f, 1.0f);
        const float size = p.startSize + (p.endSize - p.startSize) * t;
        const unsigned char alpha = static_cast<unsigned char>(static_cast<float>(p.color.a) * (1.0f - t));
        DrawCircleV(p.position, std::max(0.5f, size), Color{p.color.r, p.color.g, p.color.b, alpha});
    }

    BeginBlendMode(BLEND_ADDITIVE);
    for (const Particle& p : particles_) {
        if (!p.alive || p.lifetime <= 0.0f || !p.additive) {
            continue;
        }
        const float t = std::clamp(p.elapsed / p.lifetime, 0.0f, 1.0f);
        const float size = p.startSize + (p.endSize - p.startSize) * t;
        const unsigned char alpha = static_cast<unsigned char>(static_cast<float>(p.color.a) * (1.0f - t));
        DrawAdditiveGlow(assets, p.position, std::max(2.0f, size), Color{p.color.r, p.color.g, p.color.b, alpha});
    }
    EndBlendMode();
}

void ParticleSystem::DrawFloatingTexts(const Font& uiFont) const {
    for (const FloatingText& ft : floatingTexts_) {
        if (!ft.alive || ft.lifetime <= 0.0f) {
            continue;
        }
        const float t = std::clamp(ft.elapsed / ft.lifetime, 0.0f, 1.0f);
        const unsigned char alpha = static_cast<unsigned char>(255.0f * (1.0f - t * t));
        const float width = MeasureUiTextWidth(uiFont, ft.text.c_str(), ft.fontSize);
        const float x = ft.position.x - width * 0.5f;
        const float y = ft.position.y;

        DrawUiText(uiFont, ft.text.c_str(), x + 1.0f, y + 1.0f, ft.fontSize, Color{8, 10, 12, alpha});
        DrawUiText(uiFont, ft.text.c_str(), x, y, ft.fontSize, Color{ft.color.r, ft.color.g, ft.color.b, alpha});
    }
}

void ParticleSystem::EmitJuiceSplash(Vector2 pos, Color color, int count) {
    for (int i = 0; i < count; ++i) {
        const float angle = RandomFloat(0.0f, 6.28318f);
        const float speed = RandomFloat(45.0f, 155.0f);
        Particle p;
        p.position = pos;
        p.velocity = Vector2{std::cos(angle) * speed, std::sin(angle) * speed};
        p.color = color;
        p.startSize = RandomFloat(3.0f, 5.5f);
        p.endSize = 0.8f;
        p.drag = 4.2f;
        p.lifetime = RandomFloat(0.22f, 0.42f);
        particles_.push_back(p);
    }
}

void ParticleSystem::EmitMuzzleFlash(Vector2 pos, Color color, float radius) {
    Particle flash;
    flash.position = pos;
    flash.velocity = Vector2{0.0f, 0.0f};
    flash.color = color;
    flash.startSize = radius;
    flash.endSize = radius * 1.9f;
    flash.drag = 0.0f;
    flash.lifetime = 0.12f;
    flash.additive = true;
    particles_.push_back(flash);

    for (int i = 0; i < 4; ++i) {
        const float angle = RandomFloat(-0.65f, 0.65f);
        const float speed = RandomFloat(80.0f, 160.0f);
        Particle spark;
        spark.position = pos;
        spark.velocity = Vector2{std::cos(angle) * speed, std::sin(angle) * speed};
        spark.color = color;
        spark.startSize = RandomFloat(2.2f, 3.6f);
        spark.endSize = 0.5f;
        spark.drag = 5.5f;
        spark.lifetime = 0.16f;
        particles_.push_back(spark);
    }
}

void ParticleSystem::EmitExplosion(Vector2 pos, float blastRadius) {
    const int emberCount = 28;
    for (int i = 0; i < emberCount; ++i) {
        const float angle = RandomFloat(0.0f, 6.28318f);
        const float speed = RandomFloat(90.0f, blastRadius * 2.3f);
        Particle p;
        p.position = pos;
        p.velocity = Vector2{std::cos(angle) * speed, std::sin(angle) * speed};
        p.color = (i % 3 == 0) ? Color{255, 224, 112, 255} : Color{245, 112, 42, 255};
        p.startSize = RandomFloat(3.5f, 6.5f);
        p.endSize = 0.5f;
        p.drag = 3.2f;
        p.lifetime = RandomFloat(0.32f, 0.65f);
        particles_.push_back(p);
    }

    const int smokeCount = 16;
    for (int i = 0; i < smokeCount; ++i) {
        const float angle = RandomFloat(0.0f, 6.28318f);
        const float speed = RandomFloat(25.0f, blastRadius * 0.85f);
        Particle p;
        p.position = pos;
        p.velocity = Vector2{std::cos(angle) * speed, std::sin(angle) * speed - 18.0f};
        p.color = Color{46, 40, 38, 195};
        p.startSize = RandomFloat(9.0f, 16.0f);
        p.endSize = RandomFloat(22.0f, 30.0f);
        p.drag = 2.0f;
        p.lifetime = RandomFloat(0.55f, 0.95f);
        particles_.push_back(p);
    }
}

void ParticleSystem::EmitWallHitSparks(Vector2 pos, bool shielded) {
    const int count = shielded ? 12 : 8;
    for (int i = 0; i < count; ++i) {
        const float angle = RandomFloat(-1.35f, 1.35f);
        const float speed = RandomFloat(65.0f, 170.0f);
        Particle p;
        p.position = pos;
        p.velocity = Vector2{std::cos(angle) * speed, std::sin(angle) * speed};
        p.color = shielded ? Color{118, 228, 255, 255} : Color{236, 172, 86, 255};
        p.startSize = RandomFloat(2.5f, 4.5f);
        p.endSize = 0.5f;
        p.drag = 4.5f;
        p.lifetime = RandomFloat(0.20f, 0.38f);
        particles_.push_back(p);
    }
}

void ParticleSystem::EmitChainsawSparks(Vector2 bladePos) {
    // Tiny additive ember flare right at the saw teeth
    Particle glow;
    glow.position = Vector2{bladePos.x + RandomFloat(-3.0f, 3.0f), bladePos.y + RandomFloat(-3.0f, 3.0f)};
    glow.velocity = Vector2{RandomFloat(-35.0f, 25.0f), RandomFloat(-45.0f, 10.0f)};
    glow.color = Color{255, 196, 78, 225};
    glow.startSize = RandomFloat(2.8f, 4.2f);
    glow.endSize = 0.6f;
    glow.drag = 6.0f;
    glow.lifetime = RandomFloat(0.08f, 0.14f);
    glow.additive = true;
    particles_.push_back(glow);

    // Crisp bright orange/yellow metallic sparks spraying off the spinning chain
    const int sparkCount = GetRandomValue(2, 3);
    for (int i = 0; i < sparkCount; ++i) {
        const float angle = RandomFloat(-2.55f, 0.65f);
        const float speed = RandomFloat(75.0f, 175.0f);
        const int tone = GetRandomValue(0, 2);
        Color sparkColor{255, 228, 104, 255};
        if (tone == 1) {
            sparkColor = Color{255, 174, 52, 255};
        } else if (tone == 2) {
            sparkColor = Color{255, 126, 34, 255};
        }

        Particle spark;
        spark.position = Vector2{bladePos.x + RandomFloat(-4.0f, 4.0f), bladePos.y + RandomFloat(-5.0f, 5.0f)};
        spark.velocity = Vector2{std::cos(angle) * speed, std::sin(angle) * speed - RandomFloat(12.0f, 38.0f)};
        spark.color = sparkColor;
        spark.startSize = RandomFloat(1.5f, 2.6f);
        spark.endSize = 0.3f;
        spark.drag = 5.4f;
        spark.lifetime = RandomFloat(0.14f, 0.28f);
        particles_.push_back(spark);
    }
}

void ParticleSystem::EmitFloatingText(Vector2 pos, const char* text, Color color, float fontSize, float lifetime) {
    FloatingText ft;
    ft.position = Vector2{pos.x + RandomFloat(-10.0f, 10.0f), pos.y};
    ft.velocity = Vector2{RandomFloat(-8.0f, 8.0f), -44.0f};
    ft.text = text;
    ft.color = color;
    ft.fontSize = fontSize;
    ft.lifetime = lifetime;
    floatingTexts_.push_back(std::move(ft));
}

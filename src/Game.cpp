#include "Game.h"
#include "Config.h"
#include "Vec2Math.h"
#include "raylib.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <fstream>
#include <limits>
#include <string>

namespace {

constexpr const char* kFallbackAtmosphereShader = R"(
#version 330

in vec2 fragTexCoord;
in vec4 fragColor;

uniform sampler2D texture0;
uniform float uTime;
uniform vec2 uResolution;
uniform float uShieldActive;
uniform int uExplosionCount;
uniform vec4 uExplosions[4]; // xy = screen pixel pos, z = intensity (0..1), w = radius
uniform int dynLightCount;
uniform vec4 dynLights[16];      // xy = screen pixel position, z = radius (px), w = intensity
uniform vec3 dynLightColors[16]; // RGB color (0..1+)
uniform float uLightningFlash;   // 0.0..1.0 distant lightning boost

out vec4 finalColor;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float valueNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);

    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));

    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbmMist(vec2 p) {
    float v = 0.0;
    float amp = 0.5;
    mat2 rot = mat2(0.80, -0.60, 0.60, 0.80);
    for (int i = 0; i < 4; ++i) {
        v += amp * valueNoise(p);
        p = rot * p * 2.03 + vec2(11.4, 7.9);
        amp *= 0.5;
    }
    return v;
}

float radialLight(vec2 pixelPos, vec2 lightPos, float radius) {
    if (radius <= 0.001) return 0.0;
    float d = length(pixelPos - lightPos);
    float falloff = clamp(1.0 - d / radius, 0.0, 1.0);
    return falloff * falloff;
}

void main() {
    vec4 texel = texture(texture0, fragTexCoord);
    vec2 screenUV = vec2(fragTexCoord.x, 1.0 - fragTexCoord.y);
    vec2 pixelPos = screenUV * uResolution;

    // 1. Cinematic RE4 color grading: cool teal-slate shadows + gritty contrast + warm highlights
    float luma = dot(texel.rgb, vec3(0.299, 0.587, 0.114));
    vec3 coolShadowTint = vec3(0.72, 0.80, 0.88);
    vec3 warmHighTint = vec3(1.06, 0.98, 0.90);
    vec3 graded = mix(texel.rgb * coolShadowTint, texel.rgb * warmHighTint, smoothstep(0.18, 0.78, luma));
    graded = mix(graded, vec3(luma), 0.14);
    graded = pow(max(graded, vec3(0.0)), vec3(1.05));

    // 2. Dynamic warm lantern light pools at House windows & Wall lanterns
    float flickerA = 0.92 + 0.08 * sin(uTime * 7.3 + 0.4);
    float flickerB = 0.94 + 0.06 * sin(uTime * 5.9 + 2.1);

    float warmLight = 0.0;
    warmLight += 0.50 * flickerA * radialLight(pixelPos, vec2(52.0, 220.0), 220.0);
    warmLight += 0.45 * flickerB * radialLight(pixelPos, vec2(52.0, 390.0), 210.0);
    warmLight += 0.48 * flickerA * radialLight(pixelPos, vec2(52.0, 560.0), 220.0);
    warmLight += 0.62 * flickerB * radialLight(pixelPos, vec2(240.0, 145.0), 235.0);
    warmLight += 0.62 * flickerA * radialLight(pixelPos, vec2(240.0, 635.0), 235.0);

    vec3 litColor = graded + texel.rgb * vec3(1.08, 0.72, 0.34) * warmLight * 0.68;

    // 3. Active Defender cyan barrier energy light
    if (uShieldActive > 0.5) {
        vec2 wallClosest = vec2(240.0, clamp(pixelPos.y, 115.0, 665.0));
        float shieldGlow = radialLight(pixelPos, wallClosest, 210.0);
        float shieldPulse = 0.85 + 0.15 * sin(uTime * 6.0);
        litColor += vec3(0.16, 0.68, 0.96) * shieldGlow * 0.52 * shieldPulse;
    }

    // 4. Dynamic bright orange/yellow explosion flashes
    for (int i = 0; i < 4; ++i) {
        if (i >= uExplosionCount) break;
        vec4 expData = uExplosions[i];
        float flash = expData.z * radialLight(pixelPos, expData.xy, expData.w);
        litColor += vec3(1.20, 0.68, 0.22) * flash * 0.88;
    }

    // 4b. Dynamic projectile & combat lighting (Eggplant, Cucumber, Archer, Grenades, Explosions)
    vec3 dynLightAccum = vec3(0.0);
    for (int i = 0; i < 16; ++i) {
        if (i >= dynLightCount) break;
        vec4 light = dynLights[i];
        float intensity = max(light.w, 0.0);
        if (light.z > 0.001 && intensity > 0.0) {
            float atten = radialLight(pixelPos, light.xy, light.z) * intensity;
            dynLightAccum += max(dynLightColors[i], vec3(0.0)) * atten;
        }
    }
    litColor += dynLightAccum * (texel.rgb * 0.65 + vec3(0.35));

    // 4c. Distant lightning flash cool moonlight exposure boost
    float lightning = clamp(uLightningFlash, 0.0, 1.0);
    if (lightning > 0.001) {
        litColor += (texel.rgb * vec3(0.45, 0.58, 0.78) + vec3(0.08, 0.12, 0.19)) * lightning * 0.55;
    }

    // 5. Smooth domain-warped animated drifting ground mist across the yard
    float lawnMask = smoothstep(82.0, 145.0, pixelPos.y) * smoothstep(180.0, 340.0, pixelPos.x);
    vec2 mistUV = pixelPos * vec2(0.0042, 0.0068);
    vec2 warp = vec2(fbmMist(mistUV + vec2(uTime * 0.03, 0.0)), fbmMist(mistUV + vec2(4.2, -uTime * 0.025)));
    float mist = fbmMist(mistUV + warp * 0.75 + vec2(uTime * 0.048, -uTime * 0.01));
    float mistAlpha = smoothstep(0.42, 0.84, mist) * 0.25 * lawnMask;
    vec3 mistColor = vec3(0.20, 0.27, 0.29) + vec3(0.14, 0.20, 0.28) * lightning * 0.60;
    litColor = mix(litColor, mistColor, mistAlpha);

    // 6. Soft cinematic film vignette + subtle grain
    vec2 centered = screenUV - vec2(0.5);
    float distFromCenter = length(centered * vec2(1.04, 1.16));
    float vignette = 1.0 - smoothstep(0.35, 0.88, distFromCenter) * 0.58;
    litColor *= vignette;

    float grain = (hash21(pixelPos + fract(uTime * 17.3) * 100.0) - 0.5) * 0.025;
    litColor += vec3(grain);

    finalColor = vec4(clamp(litColor, 0.0, 1.0), texel.a) * fragColor;
}
)";

constexpr float kGrenadierBlastRadius = 135.0f;
constexpr float kChainsawSparkInterval = 0.05f; // 20 Hz continuous spark emission
constexpr int kMaxDynamicLights = 16;
constexpr const char* kHighScoreFile = "highscore.dat";

void ComputeViewportTransform(int windowW, int windowH, float& outScale, float& outOffsetX, float& outOffsetY) {
    const float targetW = static_cast<float>(Config::ScreenWidth);
    const float targetH = static_cast<float>(Config::ScreenHeight);
    if (windowW <= 0 || windowH <= 0) {
        outScale = 1.0f;
        outOffsetX = 0.0f;
        outOffsetY = 0.0f;
        return;
    }
    const float sx = static_cast<float>(windowW) / targetW;
    const float sy = static_cast<float>(windowH) / targetH;
    outScale = std::min(sx, sy);
    if (outScale <= 0.0001f) {
        outScale = 1.0f;
    }
    outOffsetX = (static_cast<float>(windowW) - targetW * outScale) * 0.5f;
    outOffsetY = (static_cast<float>(windowH) - targetH * outScale) * 0.5f;
}

void UpdateViewportMouseMapping() {
    float scale = 1.0f;
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    ComputeViewportTransform(GetScreenWidth(), GetScreenHeight(), scale, offsetX, offsetY);
    SetMouseOffset(static_cast<int>(-offsetX), static_cast<int>(-offsetY));
    SetMouseScale(1.0f / scale, 1.0f / scale);
}

Rectangle GetMainMenuStartRect() {
    return Rectangle{static_cast<float>(Config::ScreenWidth) * 0.5f - 150.0f, 294.0f, 300.0f, 58.0f};
}

Rectangle GetPauseResumeRect() {
    return Rectangle{500.0f, 390.0f, 280.0f, 48.0f};
}

Rectangle GetPauseRestartRect() {
    return Rectangle{500.0f, 452.0f, 280.0f, 48.0f};
}

Rectangle GetPauseMainMenuRect() {
    return Rectangle{500.0f, 514.0f, 280.0f, 48.0f};
}

Rectangle GetGameOverRestartRect() {
    return Rectangle{416.0f, 392.0f, 212.0f, 48.0f};
}

Rectangle GetGameOverMainMenuRect() {
    return Rectangle{652.0f, 392.0f, 212.0f, 48.0f};
}

std::string GetWaveBannerTitle(int waveNumber) {
    if (waveNumber >= 5 && waveNumber % 5 == 0) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "WAVE %d - BOSS: EL GIGANTE CHAINSAW!", waveNumber);
        return buf;
    }
    switch (waveNumber) {
    case 1:
        return "WAVE 1 - THE VILLAGE AWAKENS";
    case 2:
        return "WAVE 2 - AXE THROWERS IN THE MIST";
    case 3:
        return "WAVE 3 - CHAINSAW MANIAC APPROACHING";
    case 4:
        return "WAVE 4 - NIGHTFALL AT THE MANOR";
    default: {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "WAVE %d - THE NIGHTMARE DEEPENS", waveNumber);
        return buf;
    }
    }
}

bool TryGetProjectileLight(const Projectile& proj, float& outRadius, float& outIntensity, float outColor[3]) {
    switch (proj.type) {
    case ProjectileType::EggplantShot:
        outRadius = 78.0f;
        outIntensity = 0.58f;
        outColor[0] = 0.76f;
        outColor[1] = 0.42f;
        outColor[2] = 1.00f;
        return true;
    case ProjectileType::CucumberDroplet:
        outRadius = 68.0f;
        outIntensity = 0.52f;
        outColor[0] = 0.30f;
        outColor[1] = 0.92f;
        outColor[2] = 0.88f;
        return true;
    case ProjectileType::HeroArrow:
        outRadius = 110.0f;
        outIntensity = 0.82f;
        outColor[0] = 1.00f;
        outColor[1] = 0.88f;
        outColor[2] = 0.36f;
        return true;
    case ProjectileType::HeroGrenade:
        outRadius = 115.0f;
        outIntensity = 0.80f;
        outColor[0] = 1.00f;
        outColor[1] = 0.58f;
        outColor[2] = 0.18f;
        return true;
    case ProjectileType::ThrownAxe:
        return false;
    }
    return false;
}

void DrawWeatheredCard(Rectangle rect, Color topColor, Color botColor, Color borderColor, float borderThick) {
    const int rx = static_cast<int>(rect.x);
    const int ry = static_cast<int>(rect.y);
    const int rw = static_cast<int>(rect.width);
    const int rh = static_cast<int>(rect.height);

    // Drop shadow
    DrawRectangle(rx + 2, ry + 3, rw, rh, Color{5, 6, 8, 165});
    // Brushed metallic/leather base gradient
    DrawRectangleGradientV(rx, ry, rw, rh, topColor, botColor);
    // Subtle dark leather bottom vignette sheen
    DrawRectangleGradientV(rx + 2, ry + rh / 2, rw - 4, rh - rh / 2 - 2, Color{0, 0, 0, 0}, Color{6, 5, 5, 55});
    // Top and left inner bevel highlights
    DrawLine(rx + 2, ry + 1, rx + rw - 2, ry + 1, Color{255, 245, 224, 34});
    DrawLine(rx + 1, ry + 2, rx + 1, ry + rh - 2, Color{255, 245, 224, 20});
    // Bottom and right inner dark bevels
    DrawLine(rx + 2, ry + rh - 2, rx + rw - 2, ry + rh - 2, Color{0, 0, 0, 125});
    DrawLine(rx + rw - 2, ry + 2, rx + rw - 2, ry + rh - 2, Color{0, 0, 0, 95});
    // Recessed inner frame
    DrawRectangleLines(rx + 3, ry + 3, rw - 6, rh - 6, Color{255, 255, 255, 14});
    // Outer metallic border
    DrawRectangleLinesEx(rect, borderThick, borderColor);

    // Corner metallic rivets
    const Color rivet{158, 152, 140, 140};
    DrawRectangle(rx + 4, ry + 4, 2, 2, rivet);
    DrawRectangle(rx + rw - 6, ry + 4, 2, 2, rivet);
    DrawRectangle(rx + 4, ry + rh - 6, 2, 2, rivet);
    DrawRectangle(rx + rw - 6, ry + rh - 6, 2, 2, rivet);
}

void DrawMenuButton(const Font& uiFont, Rectangle rect, const char* label, Vector2 mousePos, Color topBase,
                    Color botBase, Color borderBase, Color hoverBorder, float fontSize) {
    const bool hovered = CheckCollisionPointRec(mousePos, rect);
    const Color topCol = hovered
                             ? Color{static_cast<unsigned char>(std::min(255, static_cast<int>(topBase.r) + 18)),
                                     static_cast<unsigned char>(std::min(255, static_cast<int>(topBase.g) + 16)),
                                     static_cast<unsigned char>(std::min(255, static_cast<int>(topBase.b) + 16)),
                                     topBase.a}
                             : topBase;
    const Color botCol = hovered
                             ? Color{static_cast<unsigned char>(std::min(255, static_cast<int>(botBase.r) + 12)),
                                     static_cast<unsigned char>(std::min(255, static_cast<int>(botBase.g) + 10)),
                                     static_cast<unsigned char>(std::min(255, static_cast<int>(botBase.b) + 10)),
                                     botBase.a}
                             : botBase;
    const Color borderCol = hovered ? hoverBorder : borderBase;
    DrawWeatheredCard(rect, topCol, botCol, borderCol, hovered ? 2.5f : 1.75f);

    const float textW = MeasureUiTextWidth(uiFont, label, fontSize);
    const float textX = rect.x + (rect.width - textW) * 0.5f;
    const float textY = rect.y + (rect.height - fontSize) * 0.5f;
    DrawUiText(uiFont, label, textX + 1.0f, textY + 1.0f, fontSize, Color{6, 6, 8, 220});
    DrawUiText(uiFont, label, textX, textY, fontSize, hovered ? Color{252, 246, 232, 255} : Config::ColorTextPrimary);
}

void DrawControlsSummaryBox(const Font& uiFont, Rectangle box) {
    DrawRectangle(static_cast<int>(box.x), static_cast<int>(box.y), static_cast<int>(box.width),
                  static_cast<int>(box.height), Color{12, 13, 16, 195});
    DrawRectangleLinesEx(box, 1.0f, Color{88, 80, 72, 200});

    const char* header = "CONTROLS";
    const float headerW = MeasureUiTextWidth(uiFont, header, 13.0f);
    DrawUiText(uiFont, header, box.x + (box.width - headerW) * 0.5f, box.y + 10.0f, 13.0f,
               Config::ColorAccentAmber);

    constexpr std::array<const char*, 4> kControls{{
        "[Q/W/E/R] Select Plant",
        "[X] Shovel (50% Refund)",
        "[1/2/3] Hero Skills",
        "[P / ESC] Pause",
    }};
    const float topY = box.y + 34.0f;
    const float availH = box.height - 42.0f;
    const float rowStep = availH / static_cast<float>(kControls.size());
    const float fontSize = (box.height >= 175.0f) ? 16.0f : 14.5f;
    for (std::size_t i = 0; i < kControls.size(); ++i) {
        const float lineW = MeasureUiTextWidth(uiFont, kControls[i], fontSize);
        const float y = topY + static_cast<float>(i) * rowStep + (rowStep - fontSize) * 0.35f;
        DrawUiText(uiFont, kControls[i], box.x + (box.width - lineW) * 0.5f, y, fontSize,
                   Config::ColorTextPrimary);
    }
}

void DrawShovelIcon(Vector2 center, float scale, Color bladeColor, Color handleColor) {
    // Diagonal handle from top-right to bottom-left, iron spade head at bottom-left
    const Vector2 gripTop{center.x + 7.5f * scale, center.y - 7.5f * scale};
    const Vector2 shaftMid{center.x - 1.5f * scale, center.y + 1.5f * scale};
    DrawLineEx(gripTop, shaftMid, 2.4f * scale, handleColor);
    // D-grip crossbar
    DrawLineEx(Vector2{gripTop.x - 2.5f * scale, gripTop.y - 2.5f * scale},
               Vector2{gripTop.x + 2.5f * scale, gripTop.y + 2.5f * scale}, 2.2f * scale, handleColor);
    // Metallic spade head
    const Vector2 tip{center.x - 8.5f * scale, center.y + 8.5f * scale};
    const Vector2 shoulderA{center.x - 4.5f * scale, center.y - 0.5f * scale};
    const Vector2 shoulderB{center.x + 0.5f * scale, center.y + 4.5f * scale};
    DrawTriangle(tip, shoulderB, shoulderA, bladeColor);
    DrawTriangleLines(tip, shoulderB, shoulderA, Color{236, 232, 224, 210});
}

void DrawWaterFlaskIcon(Vector2 center, float waterAmount, float timeSeconds) {
    // Glass flask geometry: circular bulb + slender neck
    constexpr float bulbRadius = 15.0f;
    const float bulbCenterY = center.y + 4.0f;
    const float neckWidth = 10.0f;
    const float neckTopY = center.y - 19.0f;
    const float neckBotY = bulbCenterY - bulbRadius + 3.0f;

    // Dark glass interior
    DrawRectangle(static_cast<int>(center.x - neckWidth * 0.5f), static_cast<int>(neckTopY),
                  static_cast<int>(neckWidth), static_cast<int>(neckBotY - neckTopY + 2.0f),
                  Color{10, 16, 22, 235});
    DrawCircleV(Vector2{center.x, bulbCenterY}, bulbRadius, Color{10, 16, 22, 240});

    // Dynamic cyan liquid level with animated surface wave clipped to circular bulb
    const float fillRatio = std::clamp(waterAmount / 150.0f, 0.14f, 0.94f);
    const float liquidBaseY = (bulbCenterY + bulbRadius - 2.0f) - (bulbRadius * 2.0f - 4.0f) * fillRatio;

    const int xStart = static_cast<int>(center.x - bulbRadius) + 2;
    const int xEnd = static_cast<int>(center.x + bulbRadius) - 2;
    for (int px = xStart; px <= xEnd; ++px) {
        const float dx = static_cast<float>(px) - center.x;
        const float maxDySq = (bulbRadius - 1.5f) * (bulbRadius - 1.5f) - dx * dx;
        if (maxDySq <= 0.0f) {
            continue;
        }
        const float maxDy = std::sqrt(maxDySq);
        const float bottomY = bulbCenterY + maxDy;
        const float topClipY = bulbCenterY - maxDy;

        const float wave = std::sin(timeSeconds * 4.6f + dx * 0.26f) * 1.9f +
                           std::cos(timeSeconds * 2.9f - dx * 0.18f) * 0.8f;
        const float surfaceY = std::clamp(liquidBaseY + wave, topClipY, bottomY);
        if (surfaceY < bottomY) {
            const float depthT = std::clamp((surfaceY - (bulbCenterY - bulbRadius)) / (bulbRadius * 2.0f), 0.0f, 1.0f);
            const Color deepCol{42, 148, 198, 230};
            const Color crestCol{112, 226, 248, 242};
            DrawLine(px, static_cast<int>(surfaceY), px, static_cast<int>(bottomY),
                     (depthT < 0.5f) ? crestCol : deepCol);
            // Bright animated wave meniscus
            DrawPixel(px, static_cast<int>(surfaceY), Color{198, 250, 255, 245});
        }
    }

    // Subtle rising micro-bubbles inside the liquid
    for (int b = 0; b < 2; ++b) {
        const float phase = std::fmod(timeSeconds * (0.75f + 0.25f * static_cast<float>(b)) + static_cast<float>(b) * 0.5f, 1.0f);
        const float bx = center.x + ((b == 0) ? -4.5f : 3.5f) + std::sin(timeSeconds * 3.0f + static_cast<float>(b)) * 1.5f;
        const float by = (bulbCenterY + bulbRadius - 4.0f) - phase * (bulbRadius * 1.25f * fillRatio);
        if (by > liquidBaseY + 2.5f) {
            DrawCircleV(Vector2{bx, by}, 1.3f, Color{208, 252, 255, 190});
        }
    }

    // Glass rim & specular highlight
    DrawCircleLines(static_cast<int>(center.x), static_cast<int>(bulbCenterY), bulbRadius, Color{144, 188, 210, 220});
    DrawLine(static_cast<int>(center.x - neckWidth * 0.5f), static_cast<int>(neckTopY),
             static_cast<int>(center.x - neckWidth * 0.5f), static_cast<int>(neckBotY), Color{144, 188, 210, 220});
    DrawLine(static_cast<int>(center.x + neckWidth * 0.5f), static_cast<int>(neckTopY),
             static_cast<int>(center.x + neckWidth * 0.5f), static_cast<int>(neckBotY), Color{144, 188, 210, 220});
    // Flask lip collar
    DrawRectangle(static_cast<int>(center.x - neckWidth * 0.72f), static_cast<int>(neckTopY - 2.0f),
                  static_cast<int>(neckWidth * 1.44f), 4, Color{156, 134, 98, 245});
    DrawRectangleLines(static_cast<int>(center.x - neckWidth * 0.72f), static_cast<int>(neckTopY - 2.0f),
                       static_cast<int>(neckWidth * 1.44f), 4, Color{216, 192, 148, 210});
    // Left glass reflection arc
    DrawLineEx(Vector2{center.x - 9.0f, bulbCenterY - 6.0f}, Vector2{center.x - 10.5f, bulbCenterY + 3.0f}, 1.5f,
               Color{235, 248, 255, 135});
}

std::string ResolveShaderPath(const char* relativePath) {
    if (FileExists(relativePath)) {
        return relativePath;
    }
    const char* appDir = GetApplicationDirectory();
    if (appDir != nullptr) {
        std::string fullPath = std::string(appDir) + relativePath;
        if (FileExists(fullPath.c_str())) {
            return fullPath;
        }
    }
    return "";
}

Color GetMuzzleFlashColor(ProjectileType type) {
    switch (type) {
    case ProjectileType::EggplantShot:
        return Color{205, 126, 255, 255};
    case ProjectileType::CucumberDroplet:
        return Color{96, 240, 224, 255};
    case ProjectileType::HeroGrenade:
        return Color{255, 178, 72, 255};
    case ProjectileType::HeroArrow:
        return Color{255, 236, 132, 255};
    case ProjectileType::ThrownAxe:
        return Color{216, 108, 64, 255};
    }
    return WHITE;
}

} // namespace

Game::Game()
    : placement_(Config::LawnBounds) {}

void Game::LoadGpuResources() {
    if (gpuResourcesLoaded_) {
        return;
    }

    assets_.Load();
    worldTarget_ = LoadRenderTexture(Config::ScreenWidth, Config::ScreenHeight);
    screenTarget_ = LoadRenderTexture(Config::ScreenWidth, Config::ScreenHeight);
    if (screenTarget_.texture.id > 0) {
        SetTextureFilter(screenTarget_.texture, TEXTURE_FILTER_BILINEAR);
    }

    const std::string shaderPath = ResolveShaderPath("assets/shaders/re4_atmosphere.fs");
    if (!shaderPath.empty()) {
        char* shaderSource = LoadFileText(shaderPath.c_str());
        if (shaderSource != nullptr) {
            atmosphereShader_ = LoadShaderFromMemory(nullptr, shaderSource);
            UnloadFileText(shaderSource);
        }
    }

    if (atmosphereShader_.id == 0) {
        atmosphereShader_ = LoadShaderFromMemory(nullptr, kFallbackAtmosphereShader);
    }

    if (atmosphereShader_.id > 0) {
        timeLoc_ = GetShaderLocation(atmosphereShader_, "uTime");
        resolutionLoc_ = GetShaderLocation(atmosphereShader_, "uResolution");
        shieldActiveLoc_ = GetShaderLocation(atmosphereShader_, "uShieldActive");
        explosionCountLoc_ = GetShaderLocation(atmosphereShader_, "uExplosionCount");
        explosionsLoc_ = GetShaderLocation(atmosphereShader_, "uExplosions");
        dynLightCountLoc_ = GetShaderLocation(atmosphereShader_, "dynLightCount");
        dynLightsLoc_ = GetShaderLocation(atmosphereShader_, "dynLights");
        dynLightColorsLoc_ = GetShaderLocation(atmosphereShader_, "dynLightColors");
        lightningFlashLoc_ = GetShaderLocation(atmosphereShader_, "uLightningFlash");

        const float resolution[2]{static_cast<float>(Config::ScreenWidth), static_cast<float>(Config::ScreenHeight)};
        SetShaderValue(atmosphereShader_, resolutionLoc_, resolution, SHADER_UNIFORM_VEC2);
    }

    gpuResourcesLoaded_ = true;
}

void Game::Init() {
    LoadGpuResources();
    audio_.Init();
    LoadBestWave();
    ResetRun(GameState::MainMenu, true);
}

void Game::StartNewRun() {
    ResetRun(GameState::Playing, false);
}

void Game::ResetRun(GameState targetState, bool resetWeather) {
    plants_.clear();
    zombies_.clear();
    projectiles_.clear();
    effects_.clear();
    wallHits_.clear();
    renderEntities_.clear();
    selectedPlant_.reset();
    grenadierAiming_ = false;
    shovelActive_ = false;
    chainsawSparkTimer_ = 0.0f;
    heroes_.Init();
    particles_.Init();
    decals_.Init();
    if (resetWeather) {
        weather_.Init();
    }
    cameraShake_.Reset();

    nextZombieId_ = 1;
    if (resetWeather) {
        elapsedTime_ = 0.0f;
    }
    wallMaxHp_ = Config::WallMaxHP;
    wallHp_ = Config::WallMaxHP;
    water_ = Config::StartingWater;

    state_ = targetState;
    wave_ = 1;
    newRecord_ = false;
    zombiesRemainingToSpawn_ = 0;
    spawnedInWave_ = 0;
    spawnTimer_ = 0.0f;
    spawnInterval_ = 2.0f;
    waveDelayTimer_ = Config::InitialWaveDelay;
    waveActive_ = false;
    bossSpawnedThisWave_ = false;

    waveBannerText_.clear();
    waveBannerTimer_ = 0.0f;
    waveBannerDuration_ = 2.5f;
}

void Game::LoadBestWave() {
    std::ifstream in(kHighScoreFile);
    int loaded = 0;
    if (in >> loaded && loaded > 0) {
        bestWave_ = loaded;
    } else {
        bestWave_ = 0;
    }
}

void Game::SaveBestWave() const {
    std::ofstream out(kHighScoreFile, std::ios::trunc);
    if (out) {
        out << bestWave_ << '\n';
    }
}

void Game::UpdateBestWave() {
    if (wave_ > bestWave_) {
        bestWave_ = wave_;
        newRecord_ = true;
        SaveBestWave();
    }
}

void Game::Update(float dt) {
    UpdateViewportMouseMapping();

    if (IsKeyPressed(KEY_F11) || ((IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT)) && IsKeyPressed(KEY_ENTER))) {
        ToggleBorderlessWindowed();
    }

    auto updateAudioState = [&](bool playing, bool paused) {
        bool hasChainsaw = false;
        bool chainsawAttacking = false;
        if (playing && !paused) {
            for (const Zombie& z : zombies_) {
                if (z.alive && z.type == ZombieType::Chainsaw) {
                    hasChainsaw = true;
                    if (z.animState == AnimState::Attack) {
                        chainsawAttacking = true;
                        break;
                    }
                }
            }
        }
        audio_.Update(playing, paused, hasChainsaw, chainsawAttacking, weather_.WasLightningJustTriggered());
    };

    if (state_ == GameState::MainMenu) {
        elapsedTime_ += dt;
        cameraShake_.Update(dt);
        particles_.Update(dt);
        weather_.Update(dt);
        decals_.Update(dt);
        updateAudioState(false, false);

        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE) ||
            (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
             CheckCollisionPointRec(GetMousePosition(), GetMainMenuStartRect()))) {
            StartNewRun();
        }
        return;
    }

    if (state_ == GameState::Paused) {
        updateAudioState(false, true);
        if (IsKeyPressed(KEY_P) || IsKeyPressed(KEY_ESCAPE)) {
            state_ = GameState::Playing;
            return;
        }
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            const Vector2 mousePos = GetMousePosition();
            if (CheckCollisionPointRec(mousePos, GetPauseResumeRect())) {
                state_ = GameState::Playing;
            } else if (CheckCollisionPointRec(mousePos, GetPauseRestartRect())) {
                StartNewRun();
            } else if (CheckCollisionPointRec(mousePos, GetPauseMainMenuRect())) {
                ResetRun(GameState::MainMenu, false);
            }
        }
        return;
    }

    elapsedTime_ += dt;
    cameraShake_.Update(dt);
    particles_.Update(dt);
    weather_.Update(dt);
    decals_.Update(dt);

    if (state_ == GameState::GameOver) {
        updateAudioState(false, false);
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) {
            StartNewRun();
            return;
        }
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            const Vector2 mousePos = GetMousePosition();
            if (CheckCollisionPointRec(mousePos, GetGameOverRestartRect())) {
                StartNewRun();
            } else if (CheckCollisionPointRec(mousePos, GetGameOverMainMenuRect())) {
                ResetRun(GameState::MainMenu, false);
            }
        }
        return;
    }

    if (waveBannerTimer_ > 0.0f) {
        waveBannerTimer_ = std::max(0.0f, waveBannerTimer_ - dt);
    }

    water_ += Config::WaterRegenPerSec * dt;
    heroes_.Update(dt);
    if (grenadierAiming_) {
        const Hero& grenadier = heroes_.GetHero(HeroType::Grenadier);
        if (grenadier.isCrafting || grenadier.currentAmmo <= 0) {
            grenadierAiming_ = false;
        }
    }
    HandleInput();
    if (state_ != GameState::Playing) {
        updateAudioState(false, state_ == GameState::Paused);
        return;
    }
    UpdateWaveSpawner(dt);

    const std::size_t projBeforePlants = projectiles_.size();
    const std::size_t effectsBeforePlants = effects_.size();
    for (Plant& plant : plants_) {
        UpdatePlant(plant, dt, zombies_, projectiles_, effects_);
    }

    bool playedEggplant = false;
    bool playedCucumber = false;
    for (std::size_t i = projBeforePlants; i < projectiles_.size(); ++i) {
        particles_.EmitMuzzleFlash(projectiles_[i].position, GetMuzzleFlashColor(projectiles_[i].type), 15.0f);
        if (projectiles_[i].type == ProjectileType::EggplantShot && !playedEggplant) {
            audio_.PlayEggplantShoot();
            playedEggplant = true;
        } else if (projectiles_[i].type == ProjectileType::CucumberDroplet && !playedCucumber) {
            audio_.PlayCucumberShoot();
            playedCucumber = true;
        }
    }

    if (effects_.size() > effectsBeforePlants) {
        audio_.PlayPotatoMineExplosion();
        for (std::size_t i = effectsBeforePlants; i < effects_.size(); ++i) {
            particles_.EmitExplosion(effects_[i].position, effects_[i].maxRadius);
            decals_.AddScorchCrater(effects_[i].position, effects_[i].maxRadius * 0.72f);
            cameraShake_.Trigger(7.5f, 0.28f);
        }
        for (const Zombie& z : zombies_) {
            if (z.hitFlashTimer >= 0.079f) {
                particles_.EmitFloatingText(Vector2{z.position.x, z.position.y - z.radius - 10.0f}, "-300",
                                            Color{255, 168, 74, 255}, 18.0f, 0.9f);
            }
        }
    }

    wallHits_.clear();
    const bool wallShieldActive = heroes_.IsWallShieldActive();
    for (Zombie& zombie : zombies_) {
        UpdateZombie(zombie, dt, plants_, projectiles_, wallHp_, wallShieldActive, wallHits_);
    }
    for (const WallHitEvent& hit : wallHits_) {
        particles_.EmitWallHitSparks(hit.position, wallShieldActive);
        if (hit.heavy && !wallShieldActive) {
            cameraShake_.Trigger(4.8f, 0.16f);
        }
    }

    // Continuous metallic sparks from living Chainsaw zombies while walking and attacking
    chainsawSparkTimer_ += dt;
    if (chainsawSparkTimer_ >= kChainsawSparkInterval) {
        chainsawSparkTimer_ = std::fmod(chainsawSparkTimer_, kChainsawSparkInterval);
        for (const Zombie& zombie : zombies_) {
            if (zombie.alive && zombie.type == ZombieType::Chainsaw &&
                (zombie.animState == AnimState::Walk || zombie.animState == AnimState::Attack)) {
                const Vector2 bladePos{
                    zombie.position.x - zombie.radius * 0.85f,
                    zombie.position.y + 4.0f,
                };
                particles_.EmitChainsawSparks(bladePos);
            }
        }
    }

    UpdateProjectiles(dt);

    for (ExplosionEffect& effect : effects_) {
        UpdateExplosionEffect(effect, dt);
    }

    CleanupDeadEntities();

    if (wallHp_ <= 0.0f) {
        wallHp_ = 0.0f;
        UpdateBestWave();
        state_ = GameState::GameOver;
        selectedPlant_.reset();
        grenadierAiming_ = false;
        shovelActive_ = false;
    }

    updateAudioState(state_ == GameState::Playing, state_ == GameState::Paused);
}

void Game::Draw() const {
    if (worldTarget_.id > 0) {
        BeginTextureMode(worldTarget_);
        DrawWorld();
        EndTextureMode();
    }

    const bool useScreenTarget = (screenTarget_.id > 0);
    if (useScreenTarget) {
        BeginTextureMode(screenTarget_);
    }

    ClearBackground(BLACK);

    if (worldTarget_.id > 0) {
        if (atmosphereShader_.id > 0) {
            const float shieldFlag = heroes_.IsWallShieldActive() ? 1.0f : 0.0f;
            const float lightningFlash = weather_.GetLightningIntensity();
            SetShaderValue(atmosphereShader_, timeLoc_, &elapsedTime_, SHADER_UNIFORM_FLOAT);
            SetShaderValue(atmosphereShader_, shieldActiveLoc_, &shieldFlag, SHADER_UNIFORM_FLOAT);
            SetShaderValue(atmosphereShader_, lightningFlashLoc_, &lightningFlash, SHADER_UNIFORM_FLOAT);

            std::array<float, 16> explosionData{};
            int explosionCount = 0;
            for (const ExplosionEffect& effect : effects_) {
                if (!effect.alive || effect.duration <= 0.0f || explosionCount >= 4) {
                    continue;
                }
                const float progress = std::clamp(effect.elapsed / effect.duration, 0.0f, 1.0f);
                const float intensity = (1.0f - progress) * (1.0f - progress);
                const std::size_t base = static_cast<std::size_t>(explosionCount) * 4;
                explosionData[base + 0] = effect.position.x;
                explosionData[base + 1] = effect.position.y;
                explosionData[base + 2] = intensity;
                explosionData[base + 3] = effect.maxRadius * 2.4f;
                ++explosionCount;
            }
            SetShaderValue(atmosphereShader_, explosionCountLoc_, &explosionCount, SHADER_UNIFORM_INT);
            if (explosionCount > 0) {
                SetShaderValueV(atmosphereShader_, explosionsLoc_, explosionData.data(), SHADER_UNIFORM_VEC4,
                                explosionCount);
            }

            std::array<float, kMaxDynamicLights * 4> dynLightsData{};
            std::array<float, kMaxDynamicLights * 3> dynLightColorsData{};
            int dynLightCount = 0;

            // Active explosions cast fiery amber light across nearby ground and sprites
            for (const ExplosionEffect& effect : effects_) {
                if (!effect.alive || effect.duration <= 0.0f || dynLightCount >= kMaxDynamicLights) {
                    continue;
                }
                const float progress = std::clamp(effect.elapsed / effect.duration, 0.0f, 1.0f);
                const float intensity = (1.0f - progress) * (1.0f - progress) * 0.92f;
                const std::size_t lightBase = static_cast<std::size_t>(dynLightCount) * 4;
                const std::size_t colorBase = static_cast<std::size_t>(dynLightCount) * 3;
                dynLightsData[lightBase + 0] = effect.position.x;
                dynLightsData[lightBase + 1] = effect.position.y;
                dynLightsData[lightBase + 2] = effect.maxRadius * 2.4f;
                dynLightsData[lightBase + 3] = intensity;
                dynLightColorsData[colorBase + 0] = 1.15f;
                dynLightColorsData[colorBase + 1] = 0.58f;
                dynLightColorsData[colorBase + 2] = 0.16f;
                ++dynLightCount;
            }

            // Live glowing projectiles cast colored radial light
            for (const Projectile& proj : projectiles_) {
                if (!proj.alive || dynLightCount >= kMaxDynamicLights) {
                    continue;
                }
                float lightRadius = 0.0f;
                float lightIntensity = 0.0f;
                float lightColor[3]{0.0f, 0.0f, 0.0f};
                if (!TryGetProjectileLight(proj, lightRadius, lightIntensity, lightColor)) {
                    continue;
                }
                const std::size_t lightBase = static_cast<std::size_t>(dynLightCount) * 4;
                const std::size_t colorBase = static_cast<std::size_t>(dynLightCount) * 3;
                dynLightsData[lightBase + 0] = proj.position.x;
                dynLightsData[lightBase + 1] = proj.position.y;
                dynLightsData[lightBase + 2] = lightRadius;
                dynLightsData[lightBase + 3] = lightIntensity;
                dynLightColorsData[colorBase + 0] = lightColor[0];
                dynLightColorsData[colorBase + 1] = lightColor[1];
                dynLightColorsData[colorBase + 2] = lightColor[2];
                ++dynLightCount;
            }

            SetShaderValue(atmosphereShader_, dynLightCountLoc_, &dynLightCount, SHADER_UNIFORM_INT);
            if (dynLightCount > 0) {
                SetShaderValueV(atmosphereShader_, dynLightsLoc_, dynLightsData.data(), SHADER_UNIFORM_VEC4,
                                dynLightCount);
                SetShaderValueV(atmosphereShader_, dynLightColorsLoc_, dynLightColorsData.data(), SHADER_UNIFORM_VEC3,
                                dynLightCount);
            }

            BeginShaderMode(atmosphereShader_);
        }

        const Rectangle src{0.0f, 0.0f, static_cast<float>(worldTarget_.texture.width),
                            -static_cast<float>(worldTarget_.texture.height)};
        DrawTextureRec(worldTarget_.texture, src, Vector2{0.0f, 0.0f}, WHITE);

        if (atmosphereShader_.id > 0) {
            EndShaderMode();
        }
    } else {
        DrawWorld();
    }

    if (state_ == GameState::MainMenu) {
        DrawMainMenuOverlay();
    } else {
        DrawHud();
        DrawDangerVignette();
        DrawWaveBanner();

        if (state_ == GameState::Paused) {
            DrawPauseOverlay();
        } else if (state_ == GameState::GameOver) {
            DrawGameOverOverlay();
        }
    }

    char fpsText[24];
    std::snprintf(fpsText, sizeof(fpsText), "%d FPS", GetFPS());
    DrawUiText(assets_.GetUiFont(), fpsText, static_cast<float>(Config::ScreenWidth - 78),
               static_cast<float>(Config::ScreenHeight - 24), 15.0f, Color{168, 198, 152, 220});

    if (useScreenTarget) {
        EndTextureMode();

        ClearBackground(BLACK);
        float scale = 1.0f;
        float offsetX = 0.0f;
        float offsetY = 0.0f;
        ComputeViewportTransform(GetScreenWidth(), GetScreenHeight(), scale, offsetX, offsetY);

        const Rectangle src{0.0f, 0.0f, static_cast<float>(screenTarget_.texture.width),
                            -static_cast<float>(screenTarget_.texture.height)};
        const Rectangle dst{offsetX, offsetY, static_cast<float>(Config::ScreenWidth) * scale,
                            static_cast<float>(Config::ScreenHeight) * scale};
        DrawTexturePro(screenTarget_.texture, src, dst, Vector2{0.0f, 0.0f}, 0.0f, WHITE);
    }
}

void Game::DrawWorld() const {
    ClearBackground(Config::ColorBackground);

    Camera2D cam{};
    cam.offset = cameraShake_.GetOffset();
    cam.target = Vector2{0.0f, 0.0f};
    cam.rotation = 0.0f;
    cam.zoom = 1.0f;

    BeginMode2D(cam);

    DrawBattlefieldBackdrop(assets_);
    weather_.DrawMoonbeams();
    decals_.Draw();
    DrawSortedEntities();
    DrawProjectiles();
    DrawEffects();
    particles_.Draw(assets_);
    if (state_ == GameState::Playing) {
        DrawPlacementPreview();
        DrawGrenadierAimingPreview();
        DrawShovelPreview();
    }
    DrawManorHouseBackdrop(assets_, elapsedTime_);
    heroes_.DrawHouseHeroes(assets_, elapsedTime_);
    DrawReinforcedWall(assets_, wallHp_, wallMaxHp_, elapsedTime_, heroes_.IsWallShieldActive(),
                       heroes_.GetWallShieldRemaining(), assets_.GetUiFont());
    particles_.DrawFloatingTexts(assets_.GetUiFont());
    weather_.DrawRain();
    weather_.DrawForegroundMist();
    weather_.DrawLightningFlash();

    EndMode2D();
}

void Game::Shutdown() {
    plants_.clear();
    zombies_.clear();
    projectiles_.clear();
    effects_.clear();
    wallHits_.clear();
    renderEntities_.clear();
    particles_.Clear();
    decals_.Clear();
    selectedPlant_.reset();
    grenadierAiming_ = false;
    shovelActive_ = false;
    waveBannerText_.clear();
    waveBannerTimer_ = 0.0f;

    if (worldTarget_.id > 0) {
        UnloadRenderTexture(worldTarget_);
        worldTarget_ = RenderTexture2D{};
    }
    if (screenTarget_.id > 0) {
        UnloadRenderTexture(screenTarget_);
        screenTarget_ = RenderTexture2D{};
    }
    if (atmosphereShader_.id > 0) {
        UnloadShader(atmosphereShader_);
        atmosphereShader_ = Shader{};
    }
    timeLoc_ = -1;
    resolutionLoc_ = -1;
    shieldActiveLoc_ = -1;
    explosionCountLoc_ = -1;
    explosionsLoc_ = -1;
    dynLightCountLoc_ = -1;
    dynLightsLoc_ = -1;
    dynLightColorsLoc_ = -1;
    lightningFlashLoc_ = -1;

    audio_.Shutdown();
    assets_.Unload();
    gpuResourcesLoaded_ = false;
}

void Game::HandleInput() {
    const Vector2 mousePos = GetMousePosition();

    if (IsKeyPressed(KEY_P)) {
        state_ = GameState::Paused;
        return;
    }

    if (IsKeyPressed(KEY_ESCAPE)) {
        if (selectedPlant_.has_value() || grenadierAiming_ || shovelActive_) {
            selectedPlant_.reset();
            grenadierAiming_ = false;
            shovelActive_ = false;
        } else {
            state_ = GameState::Paused;
            return;
        }
    }

    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
        selectedPlant_.reset();
        grenadierAiming_ = false;
        shovelActive_ = false;
    }

    if (IsKeyPressed(KEY_X)) {
        shovelActive_ = !shovelActive_;
        if (shovelActive_) {
            selectedPlant_.reset();
            grenadierAiming_ = false;
        }
    }

    const auto& plantDefs = GetAllPlantDefinitions();
    for (const PlantDefinition& def : plantDefs) {
        if (IsKeyPressed(def.hotkey)) {
            grenadierAiming_ = false;
            shovelActive_ = false;
            if (selectedPlant_.has_value() && *selectedPlant_ == def.type) {
                selectedPlant_.reset();
            } else {
                selectedPlant_ = def.type;
            }
            break;
        }
    }

    for (const Hero& hero : heroes_.GetHeroes()) {
        if (IsKeyPressed(hero.hotkey)) {
            shovelActive_ = false;
            if (hero.type == HeroType::Grenadier) {
                if (grenadierAiming_) {
                    const std::size_t projBefore = projectiles_.size();
                    if (heroes_.TryActivate(HeroType::Grenadier, true, mousePos, zombies_, projectiles_)) {
                        for (std::size_t i = projBefore; i < projectiles_.size(); ++i) {
                            particles_.EmitMuzzleFlash(projectiles_[i].position,
                                                       GetMuzzleFlashColor(projectiles_[i].type), 24.0f);
                        }
                    }
                    const Hero& updated = heroes_.GetHero(HeroType::Grenadier);
                    grenadierAiming_ = (!updated.isCrafting && updated.currentAmmo > 0);
                } else if (heroes_.CanActivate(HeroType::Grenadier)) {
                    grenadierAiming_ = true;
                    selectedPlant_.reset();
                }
            } else {
                grenadierAiming_ = false;
                const std::size_t projBefore = projectiles_.size();
                if (heroes_.TryActivate(hero.type, false, mousePos, zombies_, projectiles_)) {
                    if (hero.type == HeroType::Archer) {
                        audio_.PlayArrowWhistle();
                    } else if (hero.type == HeroType::Defender) {
                        audio_.PlayShieldActivate();
                    }
                    for (std::size_t i = projBefore; i < projectiles_.size(); ++i) {
                        particles_.EmitMuzzleFlash(projectiles_[i].position, GetMuzzleFlashColor(projectiles_[i].type),
                                                   24.0f);
                    }
                }
            }
            break;
        }
    }

    if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        return;
    }

    if (CheckCollisionPointRec(mousePos, Config::GetPauseRect())) {
        state_ = GameState::Paused;
        return;
    }

    if (CheckCollisionPointRec(mousePos, Config::GetShovelRect())) {
        shovelActive_ = !shovelActive_;
        if (shovelActive_) {
            selectedPlant_.reset();
            grenadierAiming_ = false;
        }
        return;
    }

    for (std::size_t i = 0; i < plantDefs.size(); ++i) {
        if (CheckCollisionPointRec(mousePos, Config::GetPlantSlotRect(i))) {
            grenadierAiming_ = false;
            shovelActive_ = false;
            const PlantType clickedType = plantDefs[i].type;
            if (selectedPlant_.has_value() && *selectedPlant_ == clickedType) {
                selectedPlant_.reset();
            } else {
                selectedPlant_ = clickedType;
            }
            return;
        }
    }

    const auto& heroes = heroes_.GetHeroes();
    for (std::size_t i = 0; i < heroes.size(); ++i) {
        if (CheckCollisionPointRec(mousePos, Config::GetHeroSlotRect(i))) {
            shovelActive_ = false;
            if (heroes[i].type == HeroType::Grenadier) {
                if (grenadierAiming_) {
                    const std::size_t projBefore = projectiles_.size();
                    if (heroes_.TryActivate(HeroType::Grenadier, true, mousePos, zombies_, projectiles_)) {
                        for (std::size_t j = projBefore; j < projectiles_.size(); ++j) {
                            particles_.EmitMuzzleFlash(projectiles_[j].position,
                                                       GetMuzzleFlashColor(projectiles_[j].type), 24.0f);
                        }
                    }
                    const Hero& updated = heroes_.GetHero(HeroType::Grenadier);
                    grenadierAiming_ = (!updated.isCrafting && updated.currentAmmo > 0);
                } else if (heroes_.CanActivate(HeroType::Grenadier)) {
                    grenadierAiming_ = true;
                    selectedPlant_.reset();
                }
                return;
            }

            grenadierAiming_ = false;
            const std::size_t projBefore = projectiles_.size();
            if (heroes_.TryActivate(heroes[i].type, true, mousePos, zombies_, projectiles_)) {
                if (heroes[i].type == HeroType::Archer) {
                    audio_.PlayArrowWhistle();
                } else if (heroes[i].type == HeroType::Defender) {
                    audio_.PlayShieldActivate();
                }
                for (std::size_t j = projBefore; j < projectiles_.size(); ++j) {
                    particles_.EmitMuzzleFlash(projectiles_[j].position, GetMuzzleFlashColor(projectiles_[j].type),
                                               24.0f);
                }
            }
            return;
        }
    }

    if (shovelActive_) {
        const int hoveredIdx = FindHoveredPlantIndex(mousePos);
        if (hoveredIdx >= 0) {
            Plant& target = plants_[static_cast<std::size_t>(hoveredIdx)];
            const int refund = target.cost / 2;
            target.alive = false;
            water_ += static_cast<float>(refund);

            char refundText[24];
            std::snprintf(refundText, sizeof(refundText), "+%d W", refund);
            particles_.EmitFloatingText(Vector2{target.position.x, target.position.y - target.radius - 12.0f},
                                        refundText, Color{102, 232, 255, 255}, 18.0f, 0.95f);
            particles_.EmitJuiceSplash(target.position, Color{128, 96, 66, 235}, 12);
            particles_.EmitJuiceSplash(target.position, Color{236, 178, 84, 215}, 5);
            shovelActive_ = false;
        }
        return;
    }

    if (grenadierAiming_) {
        if (CheckCollisionPointRec(mousePos, Config::LawnBounds)) {
            const std::size_t projBefore = projectiles_.size();
            if (heroes_.TryActivate(HeroType::Grenadier, false, mousePos, zombies_, projectiles_)) {
                for (std::size_t j = projBefore; j < projectiles_.size(); ++j) {
                    particles_.EmitMuzzleFlash(projectiles_[j].position, GetMuzzleFlashColor(projectiles_[j].type),
                                               24.0f);
                }
            }
            const Hero& updated = heroes_.GetHero(HeroType::Grenadier);
            grenadierAiming_ = (!updated.isCrafting && updated.currentAmmo > 0);
        }
        return;
    }

    if (selectedPlant_.has_value() && CheckCollisionPointRec(mousePos, placement_.GetBounds())) {
        const PlantDefinition& def = GetPlantDefinition(*selectedPlant_);
        if (CanAfford(def.cost) && placement_.CanPlace(mousePos, def.radius, plants_)) {
            water_ -= static_cast<float>(def.cost);
            plants_.push_back(CreatePlant(def.type, mousePos));
        }
    }
}

void Game::StartNextWave(int waveNumber) {
    wave_ = waveNumber;
    UpdateBestWave();
    zombiesRemainingToSpawn_ = 3 + waveNumber * 3;
    spawnedInWave_ = 0;
    spawnInterval_ = std::max(0.7f, 2.5f - static_cast<float>(waveNumber) * 0.16f);
    spawnTimer_ = 0.25f;
    waveActive_ = true;
    bossSpawnedThisWave_ = false;

    waveBannerText_ = GetWaveBannerTitle(waveNumber);
    waveBannerTimer_ = waveBannerDuration_;
}

void Game::UpdateWaveSpawner(float dt) {
    if (!waveActive_) {
        waveDelayTimer_ -= dt;
        if (waveDelayTimer_ <= 0.0f) {
            StartNextWave(wave_);
        }
        return;
    }

    if (zombiesRemainingToSpawn_ > 0) {
        spawnTimer_ -= dt;
        if (spawnTimer_ <= 0.0f) {
            SpawnWaveZombie();
            --zombiesRemainingToSpawn_;
            ++spawnedInWave_;
            spawnTimer_ = spawnInterval_;
        }
        return;
    }

    if (zombies_.empty()) {
        waveActive_ = false;
        ++wave_;
        UpdateBestWave();
        waveDelayTimer_ = Config::BetweenWaveDelay;
    }
}

void Game::SpawnWaveZombie() {
    const bool isBossWave = (wave_ >= 5 && wave_ % 5 == 0);
    const int totalInWave = 3 + wave_ * 3;
    const bool spawnBossNow =
        isBossWave && !bossSpawnedThisWave_ && zombiesRemainingToSpawn_ <= std::max(1, totalInWave / 3);

    if (spawnBossNow) {
        bossSpawnedThisWave_ = true;
        constexpr float bossRadius = 48.0f;
        const int minY = static_cast<int>(Config::LawnBounds.y + bossRadius + 10.0f);
        const int maxY = static_cast<int>(Config::LawnBounds.y + Config::LawnBounds.height - bossRadius - 10.0f);
        const float spawnY = static_cast<float>(GetRandomValue(minY, maxY));
        const float spawnX = static_cast<float>(Config::ScreenWidth) + bossRadius + 14.0f;

        Zombie boss = CreateZombie(ZombieType::Chainsaw, Vector2{spawnX, spawnY});
        boss.id = nextZombieId_++;
        boss.isBoss = true;
        boss.radius = bossRadius;
        boss.maxHp = 1400.0f + static_cast<float>(wave_) * 100.0f;
        boss.hp = boss.maxHp;
        boss.baseSpeed = 19.0f;
        boss.attackDamage = 95.0f;
        boss.waterReward = 150;
        zombies_.push_back(boss);
        return;
    }

    ZombieType chosenType = ZombieType::Villager;

    if (wave_ == 2) {
        chosenType = (GetRandomValue(0, 99) < 35) ? ZombieType::AxeThrower : ZombieType::Villager;
    } else if (wave_ >= 3) {
        const int roll = GetRandomValue(0, 99);
        const int chainsawChance = std::min(30, 12 + (wave_ - 3) * 4);
        const int axeChance = std::min(38, 28 + (wave_ - 3) * 2);

        if (roll < chainsawChance || (wave_ == 3 && zombiesRemainingToSpawn_ == 1 && spawnedInWave_ >= 3)) {
            chosenType = ZombieType::Chainsaw;
        } else if (roll < chainsawChance + axeChance) {
            chosenType = ZombieType::AxeThrower;
        } else {
            chosenType = ZombieType::Villager;
        }
    }

    const ZombieDefinition& def = GetZombieDefinition(chosenType);
    const int minY = static_cast<int>(Config::LawnBounds.y + def.radius + 10.0f);
    const int maxY = static_cast<int>(Config::LawnBounds.y + Config::LawnBounds.height - def.radius - 10.0f);
    const float spawnY = static_cast<float>(GetRandomValue(minY, maxY));
    const float spawnX = static_cast<float>(Config::ScreenWidth) + def.radius + 12.0f;

    Zombie zombie = CreateZombie(chosenType, Vector2{spawnX, spawnY});
    zombie.id = nextZombieId_++;
    zombies_.push_back(zombie);
}

Zombie* Game::FindZombieById(std::uint32_t id) {
    if (id == 0) {
        return nullptr;
    }
    for (Zombie& zombie : zombies_) {
        if (zombie.alive && zombie.id == id) {
            return &zombie;
        }
    }
    return nullptr;
}

int Game::FindHoveredPlantIndex(Vector2 mousePos) const {
    int bestIndex = -1;
    float bestDistSq = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i < plants_.size(); ++i) {
        const Plant& plant = plants_[i];
        if (!plant.alive) {
            continue;
        }
        if (CheckCollisionCircles(mousePos, 8.0f, plant.position, plant.radius)) {
            const float dx = mousePos.x - plant.position.x;
            const float dy = mousePos.y - plant.position.y;
            const float distSq = dx * dx + dy * dy;
            if (distSq < bestDistSq) {
                bestDistSq = distSq;
                bestIndex = static_cast<int>(i);
            }
        }
    }
    return bestIndex;
}

void Game::DetonateGrenade(const Projectile& grenade) {
    char dmgText[24];
    std::snprintf(dmgText, sizeof(dmgText), "-%.0f", grenade.damage);

    for (Zombie& zombie : zombies_) {
        if (!zombie.alive) {
            continue;
        }
        if (CheckCollisionCircles(grenade.targetPosition, grenade.blastRadius, zombie.position, zombie.radius)) {
            ApplyZombieDamage(zombie, grenade.damage);
            particles_.EmitFloatingText(Vector2{zombie.position.x, zombie.position.y - zombie.radius - 12.0f}, dmgText,
                                        Color{255, 174, 68, 255}, 18.0f, 0.9f);
        }
    }
    effects_.push_back(CreateExplosionEffect(grenade.targetPosition, grenade.blastRadius, 0.55f));
    decals_.AddScorchCrater(grenade.targetPosition, grenade.blastRadius * 0.72f);
    particles_.EmitExplosion(grenade.targetPosition, grenade.blastRadius);
    cameraShake_.Trigger(11.0f, 0.38f);
    audio_.PlayGrenadierExplosion();
}

void Game::UpdateProjectiles(float dt) {
    const bool wallShieldActive = heroes_.IsWallShieldActive();

    for (Projectile& proj : projectiles_) {
        if (!proj.alive) {
            continue;
        }

        if (proj.type == ProjectileType::HeroArrow) {
            if (Zombie* target = FindZombieById(proj.targetZombieId)) {
                const float speed = Vec2::Length(proj.velocity);
                const Vector2 dir = Vec2::SafeNormalize(Vec2::Sub(target->position, proj.position), Vector2{1.0f, 0.0f});
                proj.velocity = Vec2::Scale(dir, speed);
            }
        }

        UpdateProjectileMotion(proj, dt);
        if (!proj.alive) {
            continue;
        }

        if (proj.type == ProjectileType::HeroGrenade) {
            if (proj.flightElapsed >= proj.flightDuration) {
                DetonateGrenade(proj);
                proj.alive = false;
            }
            continue;
        }

        if (proj.type == ProjectileType::HeroArrow) {
            Zombie* hitTarget = FindZombieById(proj.targetZombieId);
            if (hitTarget != nullptr) {
                if (!CheckCollisionCircles(proj.position, proj.radius, hitTarget->position, hitTarget->radius)) {
                    continue;
                }
            } else {
                for (Zombie& zombie : zombies_) {
                    if (zombie.alive &&
                        CheckCollisionCircles(proj.position, proj.radius, zombie.position, zombie.radius)) {
                        hitTarget = &zombie;
                        break;
                    }
                }
            }

            if (hitTarget != nullptr) {
                ApplyZombieDamage(*hitTarget, proj.damage);
                particles_.EmitJuiceSplash(proj.position, Color{255, 224, 112, 255}, 12);
                char critText[24];
                std::snprintf(critText, sizeof(critText), "CRIT! -%.0f", proj.damage);
                particles_.EmitFloatingText(Vector2{hitTarget->position.x, hitTarget->position.y - hitTarget->radius - 14.0f},
                                            critText, Color{255, 224, 92, 255}, 20.0f, 1.0f);
                cameraShake_.Trigger(5.5f, 0.18f);
                proj.alive = false;
            }
            continue;
        }

        if (proj.team == ProjectileTeam::Player) {
            for (Zombie& zombie : zombies_) {
                if (!zombie.alive) {
                    continue;
                }
                if (CheckCollisionCircles(proj.position, proj.radius, zombie.position, zombie.radius)) {
                    ApplyZombieDamage(zombie, proj.damage);
                    if (proj.slowDuration > 0.0f) {
                        ApplyZombieSlow(zombie, proj.slowDuration, proj.slowFactor);
                    }

                    const bool isCucumber = (proj.type == ProjectileType::CucumberDroplet);
                    const Color splashColor = isCucumber ? Color{84, 224, 212, 230} : Color{186, 112, 238, 230};
                    particles_.EmitJuiceSplash(proj.position, splashColor, isCucumber ? 6 : 9);

                    char dmgText[16];
                    std::snprintf(dmgText, sizeof(dmgText), "-%.0f", proj.damage);
                    particles_.EmitFloatingText(Vector2{zombie.position.x, zombie.position.y - zombie.radius - 10.0f},
                                                dmgText, isCucumber ? Color{118, 240, 228, 255} : Color{236, 224, 248, 255},
                                                isCucumber ? 14.0f : 16.0f, 0.7f);

                    proj.alive = false;
                    break;
                }
            }
        } else {
            for (Plant& plant : plants_) {
                if (!plant.alive) {
                    continue;
                }
                if (CheckCollisionCircles(proj.position, proj.radius, plant.position, plant.radius)) {
                    plant.hp -= proj.damage;
                    if (plant.hp <= 0.0f) {
                        plant.hp = 0.0f;
                        plant.alive = false;
                    }
                    particles_.EmitJuiceSplash(proj.position, Color{112, 168, 92, 220}, 6);
                    proj.alive = false;
                    break;
                }
            }

            if (proj.alive && proj.position.x - proj.radius <= Config::WallRightEdge) {
                if (!wallShieldActive) {
                    wallHp_ = std::max(0.0f, wallHp_ - proj.damage);
                }
                particles_.EmitWallHitSparks(proj.position, wallShieldActive);
                proj.alive = false;
            }
        }
    }
}

void Game::CleanupDeadEntities() {
    for (const Zombie& zombie : zombies_) {
        if (!zombie.alive) {
            const Vector2 stainPos{zombie.position.x, zombie.position.y + zombie.radius * 0.55f};
            const Color darkSplatter =
                (zombie.type == ZombieType::Chainsaw) ? Color{48, 14, 18, 240} : Color{32, 16, 18, 230};
            decals_.AddZombieSplatter(stainPos, darkSplatter);

            // Faint purple/cyan secondary chemical or cryo stain
            const Vector2 offsetPos{
                stainPos.x + static_cast<float>(GetRandomValue(-8, 8)),
                stainPos.y + static_cast<float>(GetRandomValue(-4, 4)),
            };
            if (zombie.slowTimer > 0.0f) {
                decals_.AddZombieSplatter(offsetPos, Color{68, 194, 214, 130});
            } else if (GetRandomValue(0, 99) < 60) {
                decals_.AddZombieSplatter(offsetPos, Color{114, 60, 152, 120});
            }

            water_ += static_cast<float>(zombie.waterReward);
            char rewardText[24];
            std::snprintf(rewardText, sizeof(rewardText), "+%d Water", zombie.waterReward);
            particles_.EmitFloatingText(Vector2{zombie.position.x, zombie.position.y - zombie.radius - 24.0f},
                                        rewardText, Color{92, 228, 255, 255}, 17.0f, 1.05f);
        }
    }

    zombies_.erase(std::remove_if(zombies_.begin(), zombies_.end(), [](const Zombie& z) { return !z.alive; }),
                   zombies_.end());

    plants_.erase(std::remove_if(plants_.begin(), plants_.end(), [](const Plant& p) { return !p.alive; }),
                  plants_.end());

    projectiles_.erase(
        std::remove_if(projectiles_.begin(), projectiles_.end(), [](const Projectile& pr) { return !pr.alive; }),
        projectiles_.end());

    effects_.erase(
        std::remove_if(effects_.begin(), effects_.end(), [](const ExplosionEffect& e) { return !e.alive; }),
        effects_.end());
}

bool Game::CanAfford(int cost) const {
    return GetDisplayedWater() >= cost;
}

int Game::GetDisplayedWater() const {
    return static_cast<int>(water_);
}

void Game::DrawSortedEntities() const {
    renderEntities_.clear();
    if (renderEntities_.capacity() < plants_.size() + zombies_.size()) {
        renderEntities_.reserve(plants_.size() + zombies_.size());
    }

    for (std::size_t i = 0; i < plants_.size(); ++i) {
        const Plant& plant = plants_[i];
        if (!plant.alive) {
            continue;
        }
        renderEntities_.push_back(RenderEntity{
            RenderEntity::Kind::Plant,
            i,
            plant.position.y + plant.radius * 0.72f,
        });
    }

    for (std::size_t i = 0; i < zombies_.size(); ++i) {
        const Zombie& zombie = zombies_[i];
        if (!zombie.alive) {
            continue;
        }
        renderEntities_.push_back(RenderEntity{
            RenderEntity::Kind::Zombie,
            i,
            zombie.position.y + zombie.radius * 0.78f,
        });
    }

    std::sort(renderEntities_.begin(), renderEntities_.end(),
              [](const RenderEntity& a, const RenderEntity& b) {
                  if (a.sortY != b.sortY) {
                      return a.sortY < b.sortY;
                  }
                  if (a.kind != b.kind) {
                      return a.kind < b.kind;
                  }
                  return a.index < b.index;
              });

    for (const RenderEntity& entity : renderEntities_) {
        if (entity.kind == RenderEntity::Kind::Plant) {
            DrawPlant(plants_[entity.index], assets_, elapsedTime_);
        } else {
            DrawZombie(zombies_[entity.index], assets_);
        }
    }
}

void Game::DrawProjectiles() const {
    for (const Projectile& proj : projectiles_) {
        DrawProjectile(proj);
    }
}

void Game::DrawEffects() const {
    for (const ExplosionEffect& effect : effects_) {
        DrawExplosionEffect(effect, assets_);
    }
}

void Game::DrawPlacementPreview() const {
    if (!selectedPlant_.has_value()) {
        return;
    }

    const Vector2 mousePos = GetMousePosition();
    if (!CheckCollisionPointRec(mousePos, placement_.GetBounds())) {
        return;
    }

    const PlantDefinition& def = GetPlantDefinition(*selectedPlant_);
    const bool valid = CanAfford(def.cost) && placement_.CanPlace(mousePos, def.radius, plants_);

    const Color fill = valid ? Config::ColorPreviewValid : Config::ColorPreviewInvalid;
    const Color border = valid ? Config::ColorPreviewValidBorder : Config::ColorPreviewInvalidBorder;

    DrawCircleV(mousePos, def.radius, fill);
    DrawCircleLines(static_cast<int>(mousePos.x), static_cast<int>(mousePos.y), def.radius, border);
}

void Game::DrawGrenadierAimingPreview() const {
    const Hero& grenadier = heroes_.GetHero(HeroType::Grenadier);
    if (!grenadierAiming_ || grenadier.isCrafting || grenadier.currentAmmo <= 0) {
        return;
    }

    const Vector2 origin = Config::HeroPositions[0];
    const Vector2 mousePos = GetMousePosition();
    const float pulse = 0.5f + 0.5f * std::sin(elapsedTime_ * 7.0f);

    // Subtle origin indicator on the Grenadier
    DrawCircleLines(static_cast<int>(origin.x), static_cast<int>(origin.y), 38.0f + pulse * 3.0f,
                    Color{255, 174, 72, 165});

    if (!CheckCollisionPointRec(mousePos, Config::LawnBounds)) {
        const char* hint = "MOVE CURSOR OVER LAWN (OR PRESS [1] TO AUTO-TARGET)";
        const float hintY = std::max(Config::HudBounds.height + 10.0f, mousePos.y + 18.0f);
        const float hintW = MeasureUiTextWidth(assets_.GetUiFont(), hint, 13.0f);
        const float hintX = std::clamp(mousePos.x - hintW * 0.5f, 12.0f,
                                       static_cast<float>(Config::ScreenWidth) - hintW - 12.0f);
        DrawRectangle(static_cast<int>(hintX) - 6, static_cast<int>(hintY) - 3, static_cast<int>(hintW) + 12, 20,
                      Color{14, 14, 18, 200});
        DrawUiText(assets_.GetUiFont(), hint, hintX, hintY, 13.0f, Color{255, 188, 92, 240});
        return;
    }

    // Match the exact parabolic flight curve from Projectile.cpp
    const float distance = Vec2::Distance(origin, mousePos);
    const float arcHeight = 65.0f + distance * 0.08f;

    constexpr int kDotCount = 26;
    const float scrollOffset = std::fmod(elapsedTime_ * 1.4f, 1.0f) / static_cast<float>(kDotCount);
    for (int i = 0; i < kDotCount; ++i) {
        const float t = std::clamp(static_cast<float>(i) / static_cast<float>(kDotCount) + scrollOffset, 0.0f, 1.0f);
        const float groundX = origin.x + (mousePos.x - origin.x) * t;
        const float groundY = origin.y + (mousePos.y - origin.y) * t;
        const float arcOffsetY = -4.0f * arcHeight * t * (1.0f - t);
        const Vector2 pt{groundX, groundY + arcOffsetY};

        const unsigned char alpha = static_cast<unsigned char>(135.0f + 100.0f * std::sin(t * 3.14159f));
        const float dotR = 2.4f + 1.2f * std::sin(t * 3.14159f);
        DrawCircleV(pt, dotR, Color{255, 196, 86, alpha});
        DrawCircleV(pt, dotR * 0.45f, Color{255, 240, 188, alpha});
    }

    // Target blast-radius zone (135.0f) and reticle
    DrawCircleV(mousePos, kGrenadierBlastRadius, Color{255, 132, 48, 28});
    DrawCircleLines(static_cast<int>(mousePos.x), static_cast<int>(mousePos.y), kGrenadierBlastRadius,
                    Color{255, 174, 72, static_cast<unsigned char>(180.0f + 55.0f * pulse)});
    DrawCircleLines(static_cast<int>(mousePos.x), static_cast<int>(mousePos.y), kGrenadierBlastRadius - 1.5f,
                    Color{255, 128, 42, 110});

    // Crosshair reticle at target center
    constexpr float crossR = 14.0f;
    const Color reticleCol{255, 212, 108, 230};
    DrawCircleLines(static_cast<int>(mousePos.x), static_cast<int>(mousePos.y), crossR, reticleCol);
    DrawLineEx(Vector2{mousePos.x - crossR - 5.0f, mousePos.y}, Vector2{mousePos.x - 5.0f, mousePos.y}, 2.0f,
               reticleCol);
    DrawLineEx(Vector2{mousePos.x + 5.0f, mousePos.y}, Vector2{mousePos.x + crossR + 5.0f, mousePos.y}, 2.0f,
               reticleCol);
    DrawLineEx(Vector2{mousePos.x, mousePos.y - crossR - 5.0f}, Vector2{mousePos.x, mousePos.y - 5.0f}, 2.0f,
               reticleCol);
    DrawLineEx(Vector2{mousePos.x, mousePos.y + 5.0f}, Vector2{mousePos.x, mousePos.y + crossR + 5.0f}, 2.0f,
               reticleCol);
}

void Game::DrawShovelPreview() const {
    if (!shovelActive_) {
        return;
    }

    const Vector2 mousePos = GetMousePosition();
    const Font& uiFont = assets_.GetUiFont();
    const int hoveredIdx = FindHoveredPlantIndex(mousePos);

    if (hoveredIdx >= 0) {
        const Plant& target = plants_[static_cast<std::size_t>(hoveredIdx)];
        const float pulse = 0.5f + 0.5f * std::sin(elapsedTime_ * 8.0f);
        const float ringRadius = target.radius + 5.0f + pulse * 2.0f;

        DrawCircleV(target.position, target.radius + 3.0f, Color{214, 52, 46, 78});
        DrawCircleLines(static_cast<int>(target.position.x), static_cast<int>(target.position.y), ringRadius,
                        Color{255, 134, 68, 240});
        DrawCircleLines(static_cast<int>(target.position.x), static_cast<int>(target.position.y), ringRadius - 2.0f,
                        Color{236, 68, 58, 220});

        // Bold removal X over hovered plant
        constexpr float xSpan = 11.0f;
        const Color xCol{255, 118, 92, 230};
        DrawLineEx(Vector2{target.position.x - xSpan, target.position.y - xSpan},
                   Vector2{target.position.x + xSpan, target.position.y + xSpan}, 2.5f, xCol);
        DrawLineEx(Vector2{target.position.x + xSpan, target.position.y - xSpan},
                   Vector2{target.position.x - xSpan, target.position.y + xSpan}, 2.5f, xCol);

        // Floating refund preview pill above plant
        char refundText[24];
        std::snprintf(refundText, sizeof(refundText), "+%d W", target.cost / 2);
        constexpr float fontSize = 15.0f;
        const float textW = MeasureUiTextWidth(uiFont, refundText, fontSize);
        const float pillW = textW + 14.0f;
        const float pillX = target.position.x - pillW * 0.5f;
        const float pillY = target.position.y - target.radius - 30.0f;
        DrawRectangle(static_cast<int>(pillX), static_cast<int>(pillY), static_cast<int>(pillW), 20,
                      Color{18, 14, 16, 225});
        DrawRectangleLines(static_cast<int>(pillX), static_cast<int>(pillY), static_cast<int>(pillW), 20,
                           Color{245, 174, 72, 235});
        DrawUiText(uiFont, refundText, target.position.x - textW * 0.5f, pillY + 2.5f, fontSize,
                   Color{110, 236, 255, 255});
    } else if (mousePos.y > Config::HudBounds.height) {
        DrawCircleLines(static_cast<int>(mousePos.x), static_cast<int>(mousePos.y), 14.0f,
                        Color{236, 152, 74, 175});
        DrawShovelIcon(mousePos, 0.9f, Color{196, 202, 210, 235}, Color{174, 128, 84, 235});
    }
}

void Game::DrawHud() const {
    const Font& uiFont = assets_.GetUiFont();
    const Vector2 mousePos = GetMousePosition();

    // Weathered dark gunmetal/leather Top HUD bar
    DrawRectangleGradientV(0, 0, Config::ScreenWidth, static_cast<int>(Config::HudBounds.height),
                           Color{24, 24, 28, 250}, Color{13, 14, 17, 250});
    DrawLine(0, 1, Config::ScreenWidth, 1, Color{96, 88, 76, 140});
    DrawLine(0, static_cast<int>(Config::HudBounds.height) - 2, Config::ScreenWidth,
             static_cast<int>(Config::HudBounds.height) - 2, Color{58, 54, 48, 220});
    DrawLine(0, static_cast<int>(Config::HudBounds.height) - 1, Config::ScreenWidth,
             static_cast<int>(Config::HudBounds.height) - 1, Color{106, 98, 86, 255});
    DrawRectangleGradientV(0, static_cast<int>(Config::HudBounds.height), Config::ScreenWidth, 8, Color{0, 0, 0, 120},
                           Color{0, 0, 0, 0});

    // Water resource counter card with animated Water Flask icon (left)
    const Rectangle waterBox = Config::GetWaterBoxRect();
    DrawWeatheredCard(waterBox, Color{30, 38, 46, 255}, Color{17, 22, 28, 255}, Config::ColorWaterAccent, 1.5f);
    DrawUiText(uiFont, "WATER", waterBox.x + 10.0f, waterBox.y + 8.0f, 11.5f, Config::ColorWaterAccent);

    char waterText[24];
    std::snprintf(waterText, sizeof(waterText), "%d", GetDisplayedWater());
    DrawUiText(uiFont, waterText, waterBox.x + 10.0f, waterBox.y + 26.0f, 25.0f, Config::ColorTextPrimary);
    DrawWaterFlaskIcon(Vector2{waterBox.x + waterBox.width - 26.0f, waterBox.y + 33.0f}, water_, elapsedTime_);

    // 4 Interactive Plant slot cards (center-left)
    const auto& defs = GetAllPlantDefinitions();
    for (std::size_t i = 0; i < defs.size(); ++i) {
        const PlantDefinition& def = defs[i];
        const Rectangle slot = Config::GetPlantSlotRect(i);
        const bool isSelected = selectedPlant_.has_value() && *selectedPlant_ == def.type;
        const bool affordable = CanAfford(def.cost);

        const Color topBg = isSelected ? Color{48, 66, 54, 255} : Color{36, 33, 31, 255};
        const Color botBg = isSelected ? Color{28, 40, 33, 255} : Color{21, 19, 19, 255};
        const Color border = isSelected ? Config::ColorSlotSelectedBorder : Color{102, 92, 82, 255};
        DrawWeatheredCard(slot, topBg, botBg, border, isSelected ? 2.5f : 1.5f);

        // Recessed dark leather icon frame
        const Rectangle iconFrame{slot.x + 6.0f, slot.y + 7.0f, 27.0f, 27.0f};
        DrawRectangle(static_cast<int>(iconFrame.x), static_cast<int>(iconFrame.y), static_cast<int>(iconFrame.width),
                      static_cast<int>(iconFrame.height), Color{12, 13, 15, 220});
        DrawRectangleLinesEx(iconFrame, 1.0f, Color{84, 78, 70, 185});

        const SpriteSheet& iconSheet = assets_.GetPlantSprite(def.type);
        const Rectangle iconSrc = GetSpriteSourceRect(iconSheet, AnimState::Idle, 0);
        const Rectangle iconDst{iconFrame.x + 2.0f, iconFrame.y + 2.0f, 23.0f, 23.0f};
        DrawTexturePro(iconSheet.texture, iconSrc, iconDst, Vector2{0.0f, 0.0f}, 0.0f,
                       affordable ? WHITE : Color{140, 140, 148, 190});

        DrawUiText(uiFont, def.name, slot.x + 36.0f, slot.y + 11.0f, 12.5f, Config::ColorTextPrimary);

        char costText[24];
        std::snprintf(costText, sizeof(costText), "%d W", def.cost);
        const Color costColor = affordable ? Config::ColorWaterAccent : Config::ColorWarningRed;
        DrawUiText(uiFont, costText, slot.x + 10.0f, slot.y + 39.0f, 13.0f, costColor);

        // Keycap badge
        const float hotkeyWidth = MeasureUiTextWidth(uiFont, def.hotkeyLabel, 11.5f);
        const Rectangle keyBadge{slot.x + slot.width - hotkeyWidth - 13.0f, slot.y + 37.0f, hotkeyWidth + 7.0f, 17.0f};
        DrawRectangle(static_cast<int>(keyBadge.x), static_cast<int>(keyBadge.y), static_cast<int>(keyBadge.width),
                      static_cast<int>(keyBadge.height), Color{14, 15, 18, 210});
        DrawRectangleLinesEx(keyBadge, 1.0f, Color{86, 80, 74, 190});
        DrawUiText(uiFont, def.hotkeyLabel, keyBadge.x + 3.5f, keyBadge.y + 2.0f, 11.5f, Config::ColorTextMuted);
    }

    // 3 Hero skill cards with ammo pips / crafting progress / radial cooldown overlays (center-right)
    const auto& heroes = heroes_.GetHeroes();
    for (std::size_t i = 0; i < heroes.size(); ++i) {
        const Hero& hero = heroes[i];
        const Rectangle slot = Config::GetHeroSlotRect(i);
        const bool isActive = hero.activeTimer > 0.0f;
        const bool isAmmoHero = hero.maxAmmo > 0;
        const bool isCrafting = isAmmoHero && hero.isCrafting;
        const bool isReady = isAmmoHero ? (!isCrafting && hero.currentAmmo > 0) : (hero.currentCooldown <= 0.0f);
        const bool isAiming = (hero.type == HeroType::Grenadier && grenadierAiming_ && isReady);

        Color topBg = Color{36, 33, 32, 255};
        Color botBg = Color{21, 19, 19, 255};
        Color border = Color{102, 92, 82, 255};
        float borderThick = 1.5f;

        if (isAiming) {
            topBg = Color{68, 48, 26, 255};
            botBg = Color{40, 27, 15, 255};
            border = Color{255, 182, 74, 255};
            borderThick = 2.5f;
        } else if (isActive) {
            topBg = Color{28, 58, 72, 255};
            botBg = Color{17, 36, 46, 255};
            border = Config::ColorShieldBarrier;
            borderThick = 2.5f;
        } else if (isReady) {
            topBg = Color{46, 52, 38, 255};
            botBg = Color{28, 33, 24, 255};
            border = Config::ColorHeroReadyBorder;
            borderThick = 2.0f;
        }

        DrawWeatheredCard(slot, topBg, botBg, border, borderThick);

        // Vertical crafting/cooldown overlay curtain on card
        if (isCrafting && hero.craftDuration > 0.0f) {
            const float remainingRatio = std::clamp(hero.craftTimer / hero.craftDuration, 0.0f, 1.0f);
            const float overlayH = (slot.height - 4.0f) * remainingRatio;
            DrawRectangle(static_cast<int>(slot.x) + 2, static_cast<int>(slot.y) + 2,
                          static_cast<int>(slot.width) - 4, static_cast<int>(overlayH), Color{8, 10, 14, 130});
        } else if (!isAmmoHero && !isReady && !isActive && hero.cooldownDuration > 0.0f) {
            const float remainingRatio = std::clamp(hero.currentCooldown / hero.cooldownDuration, 0.0f, 1.0f);
            const float overlayH = (slot.height - 4.0f) * remainingRatio;
            DrawRectangle(static_cast<int>(slot.x) + 2, static_cast<int>(slot.y) + 2,
                          static_cast<int>(slot.width) - 4, static_cast<int>(overlayH), Color{8, 10, 14, 130});
        }

        // Circular hero emblem with metallic bezel + radial cooldown/active sweep
        const Vector2 emblemCenter{slot.x + slot.width - 20.0f, slot.y + slot.height * 0.5f + 5.0f};
        constexpr float emblemRadius = 13.5f;
        DrawCircleV(emblemCenter, emblemRadius + 1.5f, Color{10, 11, 14, 240});

        const SpriteSheet& heroSheet = assets_.GetHeroSprite(hero.type);
        const Rectangle hSrc = GetSpriteSourceRect(heroSheet, AnimState::Idle, 0);
        const Rectangle hDst{emblemCenter.x - 10.0f, emblemCenter.y - 10.0f, 20.0f, 20.0f};
        DrawTexturePro(heroSheet.texture, hSrc, hDst, Vector2{0.0f, 0.0f}, 0.0f,
                       (isReady || isActive) ? WHITE : Color{140, 144, 152, 220});

        if (isActive && hero.activeDuration > 0.0f) {
            const float activeAngle = 360.0f * std::clamp(hero.activeTimer / hero.activeDuration, 0.0f, 1.0f);
            DrawCircleSector(emblemCenter, emblemRadius, -90.0f, -90.0f + activeAngle, 24,
                             Color{72, 212, 255, 95});
        } else if (isCrafting && hero.craftDuration > 0.0f) {
            const float craftAngle = 360.0f * std::clamp(hero.craftTimer / hero.craftDuration, 0.0f, 1.0f);
            DrawCircleSector(emblemCenter, emblemRadius, -90.0f, -90.0f + craftAngle, 24, Color{10, 12, 16, 175});
        } else if (!isAmmoHero && !isReady && hero.cooldownDuration > 0.0f) {
            const float cdAngle = 360.0f * std::clamp(hero.currentCooldown / hero.cooldownDuration, 0.0f, 1.0f);
            DrawCircleSector(emblemCenter, emblemRadius, -90.0f, -90.0f + cdAngle, 24, Color{10, 12, 16, 175});
        }
        DrawCircleLines(static_cast<int>(emblemCenter.x), static_cast<int>(emblemCenter.y), emblemRadius, border);

        DrawUiText(uiFont, hero.hotkeyLabel, slot.x + 8.0f, slot.y + 8.0f, 12.5f,
                   isAiming ? Color{255, 204, 108, 255}
                            : (isReady ? Config::ColorHeroReadyBorder : Config::ColorTextMuted));
        DrawUiText(uiFont, hero.name, slot.x + 29.0f, slot.y + 8.0f, 13.0f, Config::ColorTextPrimary);

        if (isAiming) {
            DrawUiText(uiFont, "AIMING", slot.x + 9.0f, slot.y + 30.0f, 12.0f, Color{255, 198, 86, 255});
        } else if (isActive) {
            char activeText[24];
            std::snprintf(activeText, sizeof(activeText), "ACTIVE %.1fs", hero.activeTimer);
            DrawUiText(uiFont, activeText, slot.x + 9.0f, slot.y + 34.0f, 12.0f, Config::ColorShieldBarrier);
        } else if (isCrafting) {
            DrawUiText(uiFont, "CRAFTING...", slot.x + 9.0f, slot.y + 34.0f, 12.0f, Config::ColorAccentAmber);
        } else if (isAmmoHero) {
            char ammoText[16];
            std::snprintf(ammoText, sizeof(ammoText), "%d/%d", hero.currentAmmo, hero.maxAmmo);
            DrawUiText(uiFont, ammoText, slot.x + 9.0f, slot.y + 31.0f, 12.5f, Config::ColorHeroReadyText);
        } else if (isReady) {
            DrawUiText(uiFont, "READY", slot.x + 9.0f, slot.y + 34.0f, 13.5f, Config::ColorHeroReadyText);
        } else {
            char cdText[24];
            std::snprintf(cdText, sizeof(cdText), "%.1fs", hero.currentCooldown);
            DrawUiText(uiFont, cdText, slot.x + 9.0f, slot.y + 34.0f, 13.0f, Config::ColorAccentAmber);
        }

        // Draw ammo pips on HUD card for Grenadier & Archer when not crafting
        if (isAmmoHero && !isCrafting) {
            const float pipStartX = slot.x + 12.0f;
            const float pipY = slot.y + 50.0f;
            const float pipStep = 10.5f;
            const Color pipCol =
                (hero.type == HeroType::Grenadier) ? Color{255, 168, 62, 255} : Color{255, 224, 96, 255};
            for (int p = 0; p < hero.maxAmmo; ++p) {
                const float px = pipStartX + static_cast<float>(p) * pipStep;
                if (p < hero.currentAmmo) {
                    DrawCircleV(Vector2{px, pipY}, 3.0f, pipCol);
                } else {
                    DrawCircleLines(static_cast<int>(px), static_cast<int>(pipY), 3.0f, Color{102, 94, 86, 200});
                }
            }
        }
    }

    // Shovel button (50% water refund uproot tool)
    {
        const Rectangle shovelBox = Config::GetShovelRect();
        const bool shovelHovered = (state_ == GameState::Playing) && CheckCollisionPointRec(mousePos, shovelBox);
        const Color topBg = shovelActive_ ? Color{68, 42, 34, 255}
                                          : (shovelHovered ? Color{44, 38, 36, 255} : Color{34, 31, 30, 255});
        const Color botBg = shovelActive_ ? Color{40, 22, 18, 255} : Color{20, 18, 19, 255};
        const Color border = shovelActive_ ? Color{242, 138, 68, 255}
                                           : (shovelHovered ? Color{156, 134, 112, 255} : Color{102, 92, 82, 255});
        DrawWeatheredCard(shovelBox, topBg, botBg, border, shovelActive_ ? 2.5f : 1.5f);

        const char* shovelLabel = "SHOVEL";
        const float labelW = MeasureUiTextWidth(uiFont, shovelLabel, 10.5f);
        DrawUiText(uiFont, shovelLabel, shovelBox.x + (shovelBox.width - labelW) * 0.5f, shovelBox.y + 6.0f, 10.5f,
                   shovelActive_ ? Color{255, 196, 108, 255} : Config::ColorTextPrimary);

        DrawShovelIcon(Vector2{shovelBox.x + shovelBox.width * 0.5f, shovelBox.y + 29.0f}, 0.85f,
                       shovelActive_ ? Color{226, 232, 240, 255} : Color{176, 182, 190, 245},
                       Color{174, 126, 82, 255});

        const char* keyText = "[X]";
        const float keyW = MeasureUiTextWidth(uiFont, keyText, 11.0f);
        const Rectangle badge{shovelBox.x + (shovelBox.width - (keyW + 8.0f)) * 0.5f, shovelBox.y + 41.0f,
                              keyW + 8.0f, 15.0f};
        DrawRectangle(static_cast<int>(badge.x), static_cast<int>(badge.y), static_cast<int>(badge.width),
                      static_cast<int>(badge.height), Color{14, 15, 18, 215});
        DrawRectangleLinesEx(badge, 1.0f, shovelActive_ ? Color{242, 138, 68, 210} : Color{86, 80, 74, 190});
        DrawUiText(uiFont, keyText, badge.x + 4.0f, badge.y + 1.5f, 11.0f,
                   shovelActive_ ? Color{255, 206, 118, 255} : Config::ColorTextMuted);
    }

    // Wave indicator card + Best Wave subline
    {
        const Rectangle waveBox = Config::GetWaveBoxRect();
        const bool isBossWave = (wave_ >= 5 && wave_ % 5 == 0);
        DrawWeatheredCard(waveBox, Color{38, 29, 30, 255}, Color{22, 17, 18, 255},
                          isBossWave ? Color{208, 72, 66, 255} : Color{138, 72, 68, 255}, 1.5f);
        DrawUiText(uiFont, "WAVE", waveBox.x + 9.0f, waveBox.y + 7.0f, 11.0f, Color{198, 152, 140, 255});

        char bestText[24];
        std::snprintf(bestText, sizeof(bestText), "BEST:%d", bestWave_);
        const float bestW = MeasureUiTextWidth(uiFont, bestText, 10.5f);
        DrawUiText(uiFont, bestText, waveBox.x + waveBox.width - bestW - 8.0f, waveBox.y + 7.5f, 10.5f,
                   Config::ColorAccentAmber);

        char waveText[24];
        std::snprintf(waveText, sizeof(waveText), "%d", wave_);
        DrawUiText(uiFont, waveText, waveBox.x + 9.0f, waveBox.y + 26.0f, 24.0f, Config::ColorTextPrimary);

        if (state_ != GameState::GameOver) {
            const char* statusText = !waveActive_ ? "INCOMING" : (isBossWave ? "BOSS!" : "HOSTILES");
            const Color statusCol = !waveActive_
                                        ? Config::ColorAccentAmber
                                        : (isBossWave ? Color{255, 96, 86, 255} : Color{208, 92, 82, 230});
            const float statusW = MeasureUiTextWidth(uiFont, statusText, 10.5f);
            DrawUiText(uiFont, statusText, waveBox.x + waveBox.width - statusW - 8.0f, waveBox.y + 37.0f, 10.5f,
                       statusCol);
        }
    }

    // Compact Pause button (far top-right)
    {
        const Rectangle pauseBox = Config::GetPauseRect();
        const bool pauseHovered = (state_ == GameState::Playing) && CheckCollisionPointRec(mousePos, pauseBox);
        const bool isPaused = (state_ == GameState::Paused);
        const Color topBg = isPaused ? Color{64, 42, 42, 255}
                                     : (pauseHovered ? Color{44, 42, 46, 255} : Color{32, 32, 36, 255});
        const Color botBg = isPaused ? Color{36, 20, 22, 255} : Color{18, 18, 21, 255};
        const Color border = isPaused ? Color{216, 82, 76, 255}
                                      : (pauseHovered ? Color{168, 152, 134, 255} : Color{98, 92, 86, 255});
        DrawWeatheredCard(pauseBox, topBg, botBg, border, isPaused ? 2.0f : 1.5f);

        // Two crisp pause bars [II]
        const Color barCol = isPaused ? Color{255, 198, 112, 255} : Config::ColorTextPrimary;
        DrawRectangle(static_cast<int>(pauseBox.x) + 15, static_cast<int>(pauseBox.y) + 12, 5, 19, barCol);
        DrawRectangle(static_cast<int>(pauseBox.x) + 24, static_cast<int>(pauseBox.y) + 12, 5, 19, barCol);

        const char* pKey = "[P]";
        const float pKeyW = MeasureUiTextWidth(uiFont, pKey, 10.5f);
        DrawUiText(uiFont, pKey, pauseBox.x + (pauseBox.width - pKeyW) * 0.5f, pauseBox.y + 40.0f, 10.5f,
                   Config::ColorTextMuted);
    }
}

void Game::DrawDangerVignette() const {
    if (state_ != GameState::Playing || wallMaxHp_ <= 0.0f || wallHp_ >= wallMaxHp_ * 0.30f) {
        return;
    }

    const float hpRatio = std::clamp(wallHp_ / (wallMaxHp_ * 0.30f), 0.0f, 1.0f);
    const float severity = 1.0f - hpRatio;
    const float pulse = 0.55f + 0.45f * std::sin(elapsedTime_ * 5.2f);
    const float strength = (0.62f + 0.38f * severity) * pulse;

    const unsigned char edgeAlpha = static_cast<unsigned char>(std::clamp(135.0f * strength, 0.0f, 180.0f));
    const unsigned char borderAlpha = static_cast<unsigned char>(std::clamp(195.0f * strength, 0.0f, 235.0f));
    const Color crimson{156, 12, 18, edgeAlpha};
    const Color clearCrimson{156, 12, 18, 0};

    constexpr int edgeV = 74;
    constexpr int edgeH = 88;
    DrawRectangleGradientV(0, 0, Config::ScreenWidth, edgeV, crimson, clearCrimson);
    DrawRectangleGradientV(0, Config::ScreenHeight - edgeV, Config::ScreenWidth, edgeV, clearCrimson, crimson);
    DrawRectangleGradientH(0, 0, edgeH, Config::ScreenHeight, crimson, clearCrimson);
    DrawRectangleGradientH(Config::ScreenWidth - edgeH, 0, edgeH, Config::ScreenHeight, clearCrimson, crimson);

    DrawRectangleLinesEx(
        Rectangle{0.0f, 0.0f, static_cast<float>(Config::ScreenWidth), static_cast<float>(Config::ScreenHeight)}, 3.0f,
        Color{212, 28, 36, borderAlpha});
}

void Game::DrawWaveBanner() const {
    if ((state_ != GameState::Playing && state_ != GameState::Paused) || waveBannerTimer_ <= 0.0f ||
        waveBannerDuration_ <= 0.0f || waveBannerText_.empty()) {
        return;
    }

    const float progress = std::clamp(1.0f - (waveBannerTimer_ / waveBannerDuration_), 0.0f, 1.0f);
    float fade = 1.0f;
    if (progress < 0.20f) {
        fade = progress / 0.20f;
    } else if (progress > 0.72f) {
        fade = (1.0f - progress) / 0.28f;
    }
    fade = std::clamp(fade, 0.0f, 1.0f);
    fade = fade * fade * (3.0f - 2.0f * fade);
    if (fade <= 0.01f) {
        return;
    }

    const Font& uiFont = assets_.GetUiFont();
    const float centerX = static_cast<float>(Config::ScreenWidth) * 0.5f;
    const float centerY = static_cast<float>(Config::ScreenHeight) * 0.41f;
    constexpr float bannerH = 74.0f;
    const float topY = centerY - bannerH * 0.5f;

    const unsigned char bgAlpha = static_cast<unsigned char>(190.0f * fade);
    const unsigned char ruleAlpha = static_cast<unsigned char>(220.0f * fade);
    const unsigned char textAlpha = static_cast<unsigned char>(255.0f * fade);

    // Tapered dark horizontal cinematic band across screen center
    const int halfW = Config::ScreenWidth / 2;
    DrawRectangleGradientH(0, static_cast<int>(topY), halfW, static_cast<int>(bannerH), Color{10, 8, 10, 0},
                           Color{14, 10, 12, bgAlpha});
    DrawRectangleGradientH(halfW, static_cast<int>(topY), halfW, static_cast<int>(bannerH),
                           Color{14, 10, 12, bgAlpha}, Color{10, 8, 10, 0});

    // Metallic crimson-brass horizontal rules
    const bool isBossWave = (wave_ >= 5 && wave_ % 5 == 0);
    const float lineHalf = 360.0f * (0.85f + 0.15f * fade);
    const Color ruleCol = isBossWave ? Color{226, 62, 54, ruleAlpha} : Color{184, 52, 48, ruleAlpha};
    DrawLineEx(Vector2{centerX - lineHalf, topY + 2.0f}, Vector2{centerX + lineHalf, topY + 2.0f}, 1.5f, ruleCol);
    DrawLineEx(Vector2{centerX - lineHalf, topY + bannerH - 2.0f},
               Vector2{centerX + lineHalf, topY + bannerH - 2.0f}, 1.5f, ruleCol);

    constexpr float titleSize = 28.0f;
    const float titleW = MeasureUiTextWidth(uiFont, waveBannerText_.c_str(), titleSize);
    const float titleX = centerX - titleW * 0.5f;
    const float titleY = centerY - 19.0f;
    DrawUiText(uiFont, waveBannerText_.c_str(), titleX + 2.0f, titleY + 2.0f, titleSize,
               Color{4, 4, 6, bgAlpha});
    DrawUiText(uiFont, waveBannerText_.c_str(), titleX, titleY, titleSize,
               isBossWave ? Color{255, 214, 142, textAlpha} : Color{234, 224, 206, textAlpha});

    const char* subLabel = isBossWave ? "EL GIGANTE APPROACHES - HOLD THE LINE!" : "HOLD THE MANOR WALL";
    constexpr float subSize = 13.0f;
    const float subW = MeasureUiTextWidth(uiFont, subLabel, subSize);
    DrawUiText(uiFont, subLabel, centerX - subW * 0.5f, centerY + 13.0f, subSize,
               isBossWave ? Color{242, 114, 92, static_cast<unsigned char>(235.0f * fade)}
                          : Color{198, 150, 84, static_cast<unsigned char>(225.0f * fade)});
}

void Game::DrawMainMenuOverlay() const {
    const Font& uiFont = assets_.GetUiFont();
    const Vector2 mousePos = GetMousePosition();

    // Moody translucent backdrop allowing the live rain, mist & lantern-lit world to shine through
    DrawRectangle(0, 0, Config::ScreenWidth, Config::ScreenHeight, Color{8, 10, 12, 138});
    DrawRectangleGradientV(0, 0, Config::ScreenWidth, 140, Color{6, 7, 9, 175}, Color{6, 7, 9, 0});
    DrawRectangleGradientV(0, Config::ScreenHeight - 140, Config::ScreenWidth, 140, Color{6, 7, 9, 0},
                           Color{6, 7, 9, 185});

    const Rectangle panel{320.0f, 84.0f, 640.0f, 552.0f};
    DrawWeatheredCard(panel, Color{26, 24, 26, 232}, Color{14, 14, 16, 238}, Color{148, 66, 60, 240}, 2.5f);

    const char* title = "VEGGIES VS. ZOMBIES";
    constexpr float titleSize = 42.0f;
    const float titleW = MeasureUiTextWidth(uiFont, title, titleSize);
    const float titleX = Config::ScreenWidth * 0.5f - titleW * 0.5f;
    const float titleY = panel.y + 42.0f;
    DrawUiText(uiFont, title, titleX + 3.0f, titleY + 3.0f, titleSize, Color{6, 4, 6, 235});
    DrawUiText(uiFont, title, titleX, titleY, titleSize, Color{236, 224, 206, 255});

    DrawLineEx(Vector2{panel.x + 76.0f, panel.y + 98.0f}, Vector2{panel.x + panel.width - 76.0f, panel.y + 98.0f},
               1.5f, Color{184, 56, 50, 220});

    const char* subtitle = "SURVIVE THE VILLAGE NIGHT";
    constexpr float subSize = 18.0f;
    const float subW = MeasureUiTextWidth(uiFont, subtitle, subSize);
    DrawUiText(uiFont, subtitle, Config::ScreenWidth * 0.5f - subW * 0.5f, panel.y + 112.0f, subSize,
               Config::ColorAccentAmber);

    // Best Wave badge
    char bestText[40];
    std::snprintf(bestText, sizeof(bestText), "BEST WAVE: %d", bestWave_);
    const Rectangle bestBadge{Config::ScreenWidth * 0.5f - 110.0f, panel.y + 150.0f, 220.0f, 36.0f};
    DrawRectangle(static_cast<int>(bestBadge.x), static_cast<int>(bestBadge.y), static_cast<int>(bestBadge.width),
                  static_cast<int>(bestBadge.height), Color{16, 17, 20, 225});
    DrawRectangleLinesEx(bestBadge, 1.5f, Config::ColorAccentAmber);
    const float bestW = MeasureUiTextWidth(uiFont, bestText, 17.5f);
    DrawUiText(uiFont, bestText, Config::ScreenWidth * 0.5f - bestW * 0.5f, bestBadge.y + 9.0f, 17.5f,
               Color{246, 210, 120, 255});

    // Clickable Start Defense button
    const Rectangle startBtn = GetMainMenuStartRect();
    DrawMenuButton(uiFont, startBtn, "START DEFENSE", mousePos, Color{96, 36, 36, 255}, Color{54, 20, 22, 255},
                   Color{188, 72, 64, 255}, Color{242, 168, 84, 255}, 22.0f);

    const char* keyHint = "Press [ENTER] or [SPACE] to Begin";
    const float keyHintW = MeasureUiTextWidth(uiFont, keyHint, 13.0f);
    DrawUiText(uiFont, keyHint, Config::ScreenWidth * 0.5f - keyHintW * 0.5f, panel.y + 278.0f, 13.0f,
               Config::ColorTextMuted);

    const Rectangle controlsBox{panel.x + 44.0f, panel.y + 314.0f, panel.width - 88.0f, 198.0f};
    DrawControlsSummaryBox(uiFont, controlsBox);
}

void Game::DrawPauseOverlay() const {
    const Font& uiFont = assets_.GetUiFont();
    const Vector2 mousePos = GetMousePosition();

    DrawRectangle(0, 0, Config::ScreenWidth, Config::ScreenHeight, Color{8, 9, 12, 185});

    const Rectangle panel{390.0f, 118.0f, 500.0f, 484.0f};
    DrawWeatheredCard(panel, Color{30, 26, 28, 248}, Color{15, 14, 17, 250}, Color{168, 62, 58, 245}, 2.5f);

    const char* title = "PAUSED";
    const float titleW = MeasureUiTextWidth(uiFont, title, 34.0f);
    DrawUiText(uiFont, title, Config::ScreenWidth * 0.5f - titleW * 0.5f, panel.y + 26.0f, 34.0f,
               Config::ColorTextPrimary);

    char waveSub[32];
    std::snprintf(waveSub, sizeof(waveSub), "WAVE %d  |  BEST: %d", wave_, bestWave_);
    const float waveSubW = MeasureUiTextWidth(uiFont, waveSub, 15.0f);
    DrawUiText(uiFont, waveSub, Config::ScreenWidth * 0.5f - waveSubW * 0.5f, panel.y + 68.0f, 15.0f,
               Config::ColorAccentAmber);

    const Rectangle controlsBox{panel.x + 36.0f, panel.y + 102.0f, panel.width - 72.0f, 148.0f};
    DrawControlsSummaryBox(uiFont, controlsBox);

    DrawMenuButton(uiFont, GetPauseResumeRect(), "RESUME", mousePos, Color{42, 64, 48, 255}, Color{24, 38, 28, 255},
                   Color{98, 176, 112, 255}, Color{144, 232, 162, 255}, 19.0f);
    DrawMenuButton(uiFont, GetPauseRestartRect(), "RESTART", mousePos, Color{62, 46, 28, 255}, Color{36, 26, 16, 255},
                   Color{176, 132, 64, 255}, Color{238, 188, 96, 255}, 19.0f);
    DrawMenuButton(uiFont, GetPauseMainMenuRect(), "MAIN MENU", mousePos, Color{64, 32, 34, 255},
                   Color{36, 18, 20, 255}, Color{162, 72, 68, 255}, Color{226, 112, 102, 255}, 19.0f);

    const char* hint = "Press [P] or [ESC] to Resume";
    const float hintW = MeasureUiTextWidth(uiFont, hint, 13.0f);
    DrawUiText(uiFont, hint, Config::ScreenWidth * 0.5f - hintW * 0.5f, panel.y + 452.0f, 13.0f,
               Config::ColorTextMuted);
}

void Game::DrawGameOverOverlay() const {
    const Font& uiFont = assets_.GetUiFont();
    const Vector2 mousePos = GetMousePosition();
    DrawRectangle(0, 0, Config::ScreenWidth, Config::ScreenHeight, Color{8, 8, 10, 200});

    const Rectangle panel{380.0f, 198.0f, 520.0f, 324.0f};
    DrawWeatheredCard(panel, Color{30, 24, 26, 255}, Color{16, 14, 17, 255}, Config::ColorWallHpFill, 2.5f);

    const char* title = "THE HOUSE HAS FALLEN";
    const float titleW = MeasureUiTextWidth(uiFont, title, 28.0f);
    DrawUiText(uiFont, title, Config::ScreenWidth * 0.5f - titleW * 0.5f, panel.y + 28.0f, 28.0f,
               Config::ColorWallHpFill);

    char waveSummary[48];
    std::snprintf(waveSummary, sizeof(waveSummary), "Wave Reached: %d", wave_);
    const float waveW = MeasureUiTextWidth(uiFont, waveSummary, 22.0f);
    DrawUiText(uiFont, waveSummary, Config::ScreenWidth * 0.5f - waveW * 0.5f, panel.y + 80.0f, 22.0f,
               Config::ColorTextPrimary);

    char bestSummary[48];
    std::snprintf(bestSummary, sizeof(bestSummary), "Best Wave: %d", bestWave_);
    const float bestW = MeasureUiTextWidth(uiFont, bestSummary, 19.0f);
    DrawUiText(uiFont, bestSummary, Config::ScreenWidth * 0.5f - bestW * 0.5f, panel.y + 114.0f, 19.0f,
               Config::ColorAccentAmber);

    if (newRecord_) {
        const char* recordText = "NEW RECORD!";
        const float recordW = MeasureUiTextWidth(uiFont, recordText, 19.0f);
        DrawUiText(uiFont, recordText, Config::ScreenWidth * 0.5f - recordW * 0.5f, panel.y + 148.0f, 19.0f,
                   Color{255, 214, 82, 255});
    }

    DrawMenuButton(uiFont, GetGameOverRestartRect(), "RESTART", mousePos, Color{78, 40, 34, 255},
                   Color{44, 22, 20, 255}, Color{192, 92, 68, 255}, Color{246, 174, 86, 255}, 19.0f);
    DrawMenuButton(uiFont, GetGameOverMainMenuRect(), "MAIN MENU", mousePos, Color{42, 38, 42, 255},
                   Color{24, 22, 26, 255}, Color{122, 112, 108, 255}, Color{216, 184, 126, 255}, 19.0f);

    const char* prompt = "Press [ENTER] or [SPACE] to Restart";
    const float promptW = MeasureUiTextWidth(uiFont, prompt, 16.0f);
    DrawUiText(uiFont, prompt, Config::ScreenWidth * 0.5f - promptW * 0.5f, panel.y + 268.0f, 16.0f,
               Config::ColorAccentAmber);
}

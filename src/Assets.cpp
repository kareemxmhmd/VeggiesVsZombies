#include "Assets.h"
#include "Config.h"
#include "Hero.h"
#include "Plant.h"
#include "Zombie.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace {

constexpr const char* kHitFlashFragmentShader = R"(
#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
out vec4 finalColor;
void main() {
    vec4 texel = texture(texture0, fragTexCoord);
    if (texel.a < 0.05) discard;
    finalColor = vec4(1.0, 0.96, 0.92, texel.a);
}
)";

float HashFloat(int x, int y) {
    unsigned int h = static_cast<unsigned int>(x) * 374761393U + static_cast<unsigned int>(y) * 668265263U;
    h = (h ^ (h >> 13U)) * 1274126177U;
    h = h ^ (h >> 16U);
    return static_cast<float>(h & 0xFFFFU) / 65535.0f;
}

float SmoothNoise(float x, float y) {
    const int ix = static_cast<int>(std::floor(x));
    const int iy = static_cast<int>(std::floor(y));
    const float fx = x - static_cast<float>(ix);
    const float fy = y - static_cast<float>(iy);
    const float u = fx * fx * (3.0f - 2.0f * fx);
    const float v = fy * fy * (3.0f - 2.0f * fy);

    const float a = HashFloat(ix, iy);
    const float b = HashFloat(ix + 1, iy);
    const float c = HashFloat(ix, iy + 1);
    const float d = HashFloat(ix + 1, iy + 1);
    return (a * (1.0f - u) + b * u) * (1.0f - v) + (c * (1.0f - u) + d * u) * v;
}

Color LerpColor(Color a, Color b, float t) {
    const float k = std::clamp(t, 0.0f, 1.0f);
    return Color{
        static_cast<unsigned char>(static_cast<float>(a.r) + (static_cast<float>(b.r) - static_cast<float>(a.r)) * k),
        static_cast<unsigned char>(static_cast<float>(a.g) + (static_cast<float>(b.g) - static_cast<float>(a.g)) * k),
        static_cast<unsigned char>(static_cast<float>(a.b) + (static_cast<float>(b.b) - static_cast<float>(a.b)) * k),
        static_cast<unsigned char>(static_cast<float>(a.a) + (static_cast<float>(b.a) - static_cast<float>(a.a)) * k),
    };
}

Texture2D FinalizeProceduralImage(Image img) {
    Texture2D tex = LoadTextureFromImage(img);
    UnloadImage(img);
    SetTextureFilter(tex, TEXTURE_FILTER_BILINEAR);
    return tex;
}

void DrawOutlinedCircle(Image& img, int cx, int cy, int r, Color fill, Color outline) {
    ImageDrawCircle(&img, cx, cy, r + 3, outline);
    ImageDrawCircle(&img, cx, cy, r, fill);
}

Texture2D GenerateRadialGlowTexture() {
    constexpr int size = 128;
    Image img = GenImageColor(size, size, BLANK);
    const float half = static_cast<float>(size) * 0.5f;

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float dx = (static_cast<float>(x) + 0.5f - half) / half;
            const float dy = (static_cast<float>(y) + 0.5f - half) / half;
            const float dist = std::sqrt(dx * dx + dy * dy);
            if (dist < 1.0f) {
                const float falloff = 1.0f - dist;
                const float intensity = falloff * falloff * (0.4f + 0.6f * falloff);
                const unsigned char alpha = static_cast<unsigned char>(std::clamp(intensity * 255.0f, 0.0f, 255.0f));
                ImageDrawPixel(&img, x, y, Color{255, 255, 255, alpha});
            }
        }
    }
    return FinalizeProceduralImage(img);
}

Texture2D GenerateContactShadowTexture() {
    constexpr int size = 64;
    Image img = GenImageColor(size, size, BLANK);
    const float half = static_cast<float>(size) * 0.5f;

    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float dx = (static_cast<float>(x) + 0.5f - half) / half;
            const float dy = (static_cast<float>(y) + 0.5f - half) / half;
            const float dist = std::sqrt(dx * dx + dy * dy);
            if (dist < 1.0f) {
                const float falloff = 1.0f - dist;
                const float alpha = std::pow(falloff, 1.8f) * 230.0f;
                ImageDrawPixel(&img, x, y, Color{4, 6, 6, static_cast<unsigned char>(std::clamp(alpha, 0.0f, 255.0f))});
            }
        }
    }
    return FinalizeProceduralImage(img);
}

void DrawDeadTreeSilhouette(Image& img, int baseX, int baseY, int height, int leanDir) {
    const Color bark{10, 13, 16, 240};
    const int topY = baseY - height;
    ImageDrawLineEx(&img, Vector2{static_cast<float>(baseX), static_cast<float>(baseY)},
                    Vector2{static_cast<float>(baseX + leanDir * 6), static_cast<float>(topY)}, 6.0f, bark);
    ImageDrawLineEx(&img, Vector2{static_cast<float>(baseX + leanDir * 3), static_cast<float>(baseY - height * 0.55f)},
                    Vector2{static_cast<float>(baseX - 18 + leanDir * 4), static_cast<float>(baseY - height * 0.85f)},
                    3.0f, bark);
    ImageDrawLineEx(&img, Vector2{static_cast<float>(baseX + leanDir * 4), static_cast<float>(baseY - height * 0.65f)},
                    Vector2{static_cast<float>(baseX + 20 + leanDir * 4), static_cast<float>(baseY - height * 0.92f)},
                    3.0f, bark);
    ImageDrawLineEx(&img, Vector2{static_cast<float>(baseX + leanDir * 5), static_cast<float>(topY + 6)},
                    Vector2{static_cast<float>(baseX + leanDir * 14), static_cast<float>(topY - 14)}, 2.0f, bark);
}

Texture2D GenerateBattlefieldBackground() {
    constexpr int w = Config::ScreenWidth;
    constexpr int h = Config::ScreenHeight;
    Image img = GenImageColor(w, h, Color{14, 17, 20, 255});

    Color* pixels = static_cast<Color*>(img.data);

    // Sky/horizon dusk gradient + organic textured lawn & perimeter
    for (int y = 0; y < h; ++y) {
        const float ny = static_cast<float>(y) / static_cast<float>(h);
        const Color skyTop{11, 16, 24, 255};
        const Color skyHorizon{24, 34, 38, 255};
        const Color earthBottom{16, 20, 17, 255};

        for (int x = 0; x < w; ++x) {
            Color c = (ny < 0.18f) ? LerpColor(skyTop, skyHorizon, ny / 0.18f)
                                   : LerpColor(skyHorizon, earthBottom, (ny - 0.18f) / 0.82f);

            const bool inLawn = (x >= static_cast<int>(Config::LawnBounds.x) &&
                                 x <= static_cast<int>(Config::LawnBounds.x + Config::LawnBounds.width) &&
                                 y >= static_cast<int>(Config::LawnBounds.y) &&
                                 y <= static_cast<int>(Config::LawnBounds.y + Config::LawnBounds.height));

            if (inLawn) {
                const float n1 = SmoothNoise(static_cast<float>(x) * 0.025f, static_cast<float>(y) * 0.025f);
                const float n2 = SmoothNoise(static_cast<float>(x) * 0.085f + 17.3f, static_cast<float>(y) * 0.085f);
                const float mixVal = n1 * 0.65f + n2 * 0.35f;

                const Color dampSoil{26, 31, 24, 255};
                const Color darkGrass{33, 47, 32, 255};
                const Color mossPatch{44, 58, 38, 255};
                c = (mixVal < 0.52f) ? LerpColor(dampSoil, darkGrass, mixVal / 0.52f)
                                     : LerpColor(darkGrass, mossPatch, (mixVal - 0.52f) / 0.48f);

                // Subtle worn battle lanes where zombies march toward the wall
                const float laneWave = std::sin(static_cast<float>(y - 110) * 0.033f) * 0.5f + 0.5f;
                const float trailNoise = SmoothNoise(static_cast<float>(x) * 0.015f, static_cast<float>(y) * 0.04f);
                if (laneWave > 0.72f && trailNoise > 0.42f) {
                    c = LerpColor(c, Color{42, 36, 29, 255}, 0.36f);
                }

                // Soft vignette around lawn borders
                const float dxEdge = std::min(static_cast<float>(x) - Config::LawnBounds.x,
                                              Config::LawnBounds.x + Config::LawnBounds.width - static_cast<float>(x));
                const float dyEdge = std::min(static_cast<float>(y) - Config::LawnBounds.y,
                                              Config::LawnBounds.y + Config::LawnBounds.height - static_cast<float>(y));
                const float edgeDist = std::min(dxEdge, dyEdge);
                if (edgeDist < 28.0f) {
                    c = LerpColor(Color{13, 16, 15, 255}, c, std::clamp(edgeDist / 28.0f, 0.0f, 1.0f));
                }
            } else {
                const float bgNoise = SmoothNoise(static_cast<float>(x) * 0.04f, static_cast<float>(y) * 0.04f);
                c = LerpColor(c, Color{19, 24, 24, 255}, bgNoise * 0.35f);
            }

            pixels[y * w + x] = c;
        }
    }

    // Moonlit glow high on right horizon
    ImageDrawCircle(&img, 1080, 104, 48, Color{140, 166, 178, 28});
    ImageDrawCircle(&img, 1080, 104, 24, Color{206, 222, 224, 90});

    // Distant dead tree silhouettes behind the upper fence & right spawn woods
    const int treeXs[]{320, 415, 535, 690, 845, 980, 1140, 1235, 1262};
    for (int i = 0; i < 9; ++i) {
        const int tx = treeXs[i];
        const int ty = (tx > 1215) ? 670 : 114;
        const int th = (tx > 1215) ? 95 + (i % 3) * 28 : 42 + (i % 3) * 14;
        DrawDeadTreeSilhouette(img, tx, ty, th, (i % 2 == 0) ? 1 : -1);
    }

    // Extra twisted woods along the right spawn edge
    for (int y = 160; y < 680; y += 78) {
        DrawDeadTreeSilhouette(img, 1244 + (y % 20), y, 70, (y % 3 == 0) ? -1 : 1);
    }

    // Grass tufts & pebble details scattered across the lawn
    for (int i = 0; i < 180; ++i) {
        const int gx = static_cast<int>(Config::LawnBounds.x) + 18 + static_cast<int>(HashFloat(i, 11) * 920.0f);
        const int gy = static_cast<int>(Config::LawnBounds.y) + 16 + static_cast<int>(HashFloat(i, 37) * 528.0f);
        if (i % 4 == 0) {
            ImageDrawCircle(&img, gx, gy, 2, Color{56, 54, 46, 160});
        } else {
            const Color tuft{48, 72, 44, 185};
            ImageDrawLine(&img, gx, gy, gx - 3, gy - 6, tuft);
            ImageDrawLine(&img, gx, gy, gx + 1, gy - 7, tuft);
            ImageDrawLine(&img, gx, gy, gx + 4, gy - 5, tuft);
        }
    }

    // Wooden perimeter fence along top and bottom of Playable Lawn
    const int lx = static_cast<int>(Config::LawnBounds.x);
    const int lw = static_cast<int>(Config::LawnBounds.width);
    const int lyTop = static_cast<int>(Config::LawnBounds.y);
    const int lyBot = static_cast<int>(Config::LawnBounds.y + Config::LawnBounds.height);
    ImageDrawRectangle(&img, lx, lyTop - 5, lw, 6, Color{56, 42, 32, 255});
    ImageDrawRectangle(&img, lx, lyBot - 1, lw, 6, Color{56, 42, 32, 255});
    for (int px = lx + 20; px < lx + lw; px += 80) {
        ImageDrawRectangle(&img, px, lyTop - 10, 9, 14, Color{72, 54, 40, 255});
        ImageDrawRectangle(&img, px, lyBot - 5, 9, 14, Color{72, 54, 40, 255});
    }

    return FinalizeProceduralImage(img);
}

Texture2D GenerateEggplantSprite() {
    Image img = GenImageColor(96, 96, BLANK);
    ImageDrawRectangle(&img, 43, 10, 10, 14, Color{42, 86, 46, 255});
    ImageDrawCircle(&img, 38, 25, 10, Color{44, 96, 48, 255});
    ImageDrawCircle(&img, 58, 25, 10, Color{44, 96, 48, 255});
    DrawOutlinedCircle(img, 48, 56, 27, Color{96, 46, 134, 255}, Color{24, 14, 34, 255});
    ImageDrawCircle(&img, 48, 40, 19, Color{112, 58, 152, 255});
    ImageDrawCircle(&img, 36, 46, 6, Color{162, 108, 206, 180});
    ImageDrawCircle(&img, 40, 50, 5, Color{240, 236, 224, 255});
    ImageDrawCircle(&img, 58, 50, 5, Color{240, 236, 224, 255});
    ImageDrawCircle(&img, 42, 50, 2, Color{20, 18, 24, 255});
    ImageDrawCircle(&img, 60, 50, 2, Color{20, 18, 24, 255});
    ImageDrawLine(&img, 35, 43, 45, 45, Color{24, 14, 34, 255});
    ImageDrawLine(&img, 53, 45, 63, 43, Color{24, 14, 34, 255});
    return FinalizeProceduralImage(img);
}

Texture2D GenerateCabbageSprite() {
    Image img = GenImageColor(96, 96, BLANK);
    DrawOutlinedCircle(img, 32, 56, 20, Color{46, 96, 52, 255}, Color{16, 30, 18, 255});
    DrawOutlinedCircle(img, 64, 56, 20, Color{46, 96, 52, 255}, Color{16, 30, 18, 255});
    DrawOutlinedCircle(img, 48, 50, 27, Color{68, 134, 74, 255}, Color{16, 30, 18, 255});
    ImageDrawCircle(&img, 48, 42, 16, Color{96, 164, 98, 255});
    ImageDrawCircle(&img, 48, 52, 14, Color{84, 150, 88, 255});
    ImageDrawRectangle(&img, 35, 44, 9, 6, Color{238, 242, 226, 255});
    ImageDrawRectangle(&img, 52, 44, 9, 6, Color{238, 242, 226, 255});
    ImageDrawRectangle(&img, 39, 45, 4, 4, Color{22, 26, 22, 255});
    ImageDrawRectangle(&img, 56, 45, 4, 4, Color{22, 26, 22, 255});
    ImageDrawLine(&img, 33, 42, 45, 44, Color{18, 28, 18, 255});
    ImageDrawLine(&img, 51, 44, 63, 42, Color{18, 28, 18, 255});
    return FinalizeProceduralImage(img);
}

Texture2D GenerateCucumberSprite() {
    Image img = GenImageColor(96, 96, BLANK);
    ImageDrawCircle(&img, 48, 28, 18, Color{20, 34, 28, 255});
    ImageDrawCircle(&img, 48, 66, 20, Color{20, 34, 28, 255});
    ImageDrawRectangle(&img, 29, 28, 38, 38, Color{20, 34, 28, 255});

    ImageDrawCircle(&img, 48, 28, 15, Color{44, 138, 114, 255});
    ImageDrawCircle(&img, 48, 66, 17, Color{44, 138, 114, 255});
    ImageDrawRectangle(&img, 32, 28, 32, 38, Color{44, 138, 114, 255});

    ImageDrawRectangle(&img, 45, 8, 6, 8, Color{68, 168, 132, 255});
    ImageDrawCircle(&img, 39, 46, 3, Color{112, 228, 206, 220});
    ImageDrawCircle(&img, 57, 60, 3, Color{112, 228, 206, 220});

    ImageDrawCircle(&img, 42, 38, 5, Color{216, 250, 248, 255});
    ImageDrawCircle(&img, 56, 38, 5, Color{216, 250, 248, 255});
    ImageDrawCircle(&img, 44, 38, 2, Color{16, 48, 56, 255});
    ImageDrawCircle(&img, 58, 38, 2, Color{16, 48, 56, 255});
    return FinalizeProceduralImage(img);
}

Texture2D GeneratePotatoSprite() {
    Image img = GenImageColor(96, 96, BLANK);
    ImageDrawRectangle(&img, 45, 16, 6, 16, Color{84, 72, 56, 255});
    DrawOutlinedCircle(img, 38, 60, 22, Color{138, 98, 56, 255}, Color{30, 20, 12, 255});
    DrawOutlinedCircle(img, 58, 60, 22, Color{138, 98, 56, 255}, Color{30, 20, 12, 255});
    ImageDrawCircle(&img, 48, 52, 24, Color{154, 112, 66, 255});
    ImageDrawCircle(&img, 34, 62, 4, Color{102, 70, 38, 255});
    ImageDrawCircle(&img, 62, 66, 4, Color{102, 70, 38, 255});
    ImageDrawCircle(&img, 40, 50, 5, Color{242, 234, 218, 255});
    ImageDrawCircle(&img, 56, 50, 5, Color{242, 234, 218, 255});
    ImageDrawCircle(&img, 40, 50, 2, Color{24, 18, 14, 255});
    ImageDrawCircle(&img, 56, 50, 2, Color{24, 18, 14, 255});
    return FinalizeProceduralImage(img);
}

Texture2D GenerateVillagerSprite() {
    Image img = GenImageColor(96, 96, BLANK);
    ImageDrawRectangle(&img, 32, 40, 36, 38, Color{22, 18, 18, 255});
    ImageDrawRectangle(&img, 35, 43, 30, 32, Color{72, 60, 50, 255});
    ImageDrawRectangle(&img, 40, 48, 18, 24, Color{48, 42, 38, 255});
    ImageDrawRectangle(&img, 14, 48, 22, 9, Color{22, 18, 18, 255});
    ImageDrawRectangle(&img, 16, 50, 18, 5, Color{122, 114, 98, 255});
    DrawOutlinedCircle(img, 44, 30, 16, Color{128, 118, 102, 255}, Color{22, 18, 18, 255});
    ImageDrawCircle(&img, 37, 29, 3, Color{245, 76, 48, 255});
    ImageDrawCircle(&img, 46, 29, 3, Color{245, 76, 48, 255});
    ImageDrawRectangle(&img, 36, 75, 9, 14, Color{36, 30, 28, 255});
    ImageDrawRectangle(&img, 53, 75, 9, 14, Color{36, 30, 28, 255});
    return FinalizeProceduralImage(img);
}

Texture2D GenerateAxeThrowerSprite() {
    Image img = GenImageColor(96, 96, BLANK);
    ImageDrawRectangle(&img, 33, 40, 36, 38, Color{24, 16, 16, 255});
    ImageDrawRectangle(&img, 36, 43, 30, 32, Color{106, 48, 42, 255});
    DrawOutlinedCircle(img, 46, 29, 15, Color{134, 116, 102, 255}, Color{24, 16, 16, 255});
    ImageDrawCircle(&img, 39, 28, 3, Color{255, 132, 54, 255});
    ImageDrawCircle(&img, 47, 28, 3, Color{255, 132, 54, 255});
    ImageDrawRectangle(&img, 18, 30, 6, 30, Color{92, 62, 42, 255});
    ImageDrawRectangle(&img, 10, 24, 14, 14, Color{186, 194, 204, 255});
    ImageDrawRectangle(&img, 10, 24, 5, 14, Color{234, 238, 244, 255});
    ImageDrawRectangle(&img, 37, 75, 9, 14, Color{40, 28, 26, 255});
    ImageDrawRectangle(&img, 54, 75, 9, 14, Color{40, 28, 26, 255});
    return FinalizeProceduralImage(img);
}

Texture2D GenerateChainsawSprite() {
    Image img = GenImageColor(128, 128, BLANK);
    ImageDrawRectangle(&img, 44, 46, 54, 56, Color{22, 14, 14, 255});
    ImageDrawRectangle(&img, 48, 50, 46, 48, Color{98, 28, 34, 255});
    DrawOutlinedCircle(img, 66, 34, 20, Color{148, 124, 92, 255}, Color{24, 16, 14, 255});
    ImageDrawRectangle(&img, 50, 30, 20, 6, Color{26, 18, 16, 255});
    ImageDrawCircle(&img, 58, 33, 3, Color{255, 58, 48, 255});
    ImageDrawRectangle(&img, 8, 60, 44, 14, Color{176, 184, 192, 255});
    ImageDrawRectangle(&img, 8, 60, 44, 4, Color{236, 240, 246, 255});
    for (int x = 10; x < 48; x += 7) {
        ImageDrawRectangle(&img, x, 57, 3, 3, Color{224, 230, 236, 255});
        ImageDrawRectangle(&img, x, 74, 3, 3, Color{224, 230, 236, 255});
    }
    ImageDrawRectangle(&img, 44, 54, 24, 24, Color{212, 128, 36, 255});
    ImageDrawRectangle(&img, 48, 58, 14, 8, Color{34, 28, 26, 255});
    ImageDrawRectangle(&img, 48, 100, 14, 18, Color{32, 24, 24, 255});
    ImageDrawRectangle(&img, 74, 100, 14, 18, Color{32, 24, 24, 255});
    return FinalizeProceduralImage(img);
}

Texture2D GenerateGrenadierSprite() {
    Image img = GenImageColor(96, 96, BLANK);
    ImageDrawRectangle(&img, 28, 42, 40, 40, Color{22, 24, 20, 255});
    ImageDrawRectangle(&img, 31, 45, 34, 34, Color{78, 92, 62, 255});
    ImageDrawCircle(&img, 40, 56, 5, Color{148, 124, 62, 255});
    ImageDrawCircle(&img, 52, 64, 5, Color{148, 124, 62, 255});
    DrawOutlinedCircle(img, 48, 30, 15, Color{198, 162, 134, 255}, Color{22, 20, 18, 255});
    DrawOutlinedCircle(img, 48, 24, 16, Color{66, 78, 56, 255}, Color{22, 20, 18, 255});
    ImageDrawCircle(&img, 54, 31, 3, Color{28, 24, 22, 255});
    return FinalizeProceduralImage(img);
}

Texture2D GenerateArcherSprite() {
    Image img = GenImageColor(96, 96, BLANK);
    ImageDrawRectangle(&img, 28, 42, 38, 40, Color{18, 24, 22, 255});
    ImageDrawRectangle(&img, 31, 45, 32, 34, Color{48, 86, 68, 255});
    DrawOutlinedCircle(img, 47, 30, 15, Color{198, 162, 134, 255}, Color{18, 24, 22, 255});
    DrawOutlinedCircle(img, 44, 27, 16, Color{38, 72, 56, 255}, Color{18, 24, 22, 255});
    ImageDrawCircle(&img, 53, 30, 3, Color{28, 24, 22, 255});
    ImageDrawCircleLines(&img, 60, 48, 22, Color{168, 118, 68, 255});
    ImageDrawLine(&img, 60, 26, 60, 70, Color{224, 214, 192, 255});
    return FinalizeProceduralImage(img);
}

Texture2D GenerateDefenderSprite() {
    Image img = GenImageColor(96, 96, BLANK);
    ImageDrawRectangle(&img, 26, 40, 42, 42, Color{20, 24, 30, 255});
    ImageDrawRectangle(&img, 29, 43, 36, 36, Color{72, 86, 108, 255});
    DrawOutlinedCircle(img, 46, 28, 15, Color{112, 124, 142, 255}, Color{20, 24, 30, 255});
    ImageDrawRectangle(&img, 44, 26, 12, 4, Color{96, 212, 246, 255});
    ImageDrawRectangle(&img, 54, 34, 22, 44, Color{22, 30, 40, 255});
    ImageDrawRectangle(&img, 57, 37, 16, 38, Color{62, 138, 182, 255});
    ImageDrawRectangle(&img, 63, 44, 4, 24, Color{162, 232, 252, 255});
    return FinalizeProceduralImage(img);
}

std::string ResolveAssetPath(const char* relativePath) {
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

} // namespace

void AssetManager::Load() {
    if (loaded_) {
        return;
    }

    static_assert(std::tuple_size<decltype(plantSprites_)>::value == PlantTypeCount,
                  "Plant sprite array size must match PlantType::Count");
    static_assert(std::tuple_size<decltype(zombieSprites_)>::value == static_cast<std::size_t>(ZombieType::Count),
                  "Zombie sprite array size must match ZombieType::Count");
    static_assert(std::tuple_size<decltype(heroSprites_)>::value == HeroTypeCount,
                  "Hero sprite array size must match HeroType::Count");

    backgroundTexture_ = LoadOrGenerateTexture("assets/sprites/background.png", GenerateBattlefieldBackground);
    glowTexture_ = GenerateRadialGlowTexture();
    shadowTexture_ = GenerateContactShadowTexture();

    plantSprites_[static_cast<std::size_t>(PlantType::Eggplant)] = LoadOrGenerateSpriteSheet(
        "assets/sprites/eggplant_sheet.png", "assets/sprites/eggplant.png", GenerateEggplantSprite);
    plantSprites_[static_cast<std::size_t>(PlantType::Cabbage)] = LoadOrGenerateSpriteSheet(
        "assets/sprites/cabbage_sheet.png", "assets/sprites/cabbage.png", GenerateCabbageSprite);
    plantSprites_[static_cast<std::size_t>(PlantType::Cucumber)] = LoadOrGenerateSpriteSheet(
        "assets/sprites/cucumber_sheet.png", "assets/sprites/cucumber.png", GenerateCucumberSprite);
    plantSprites_[static_cast<std::size_t>(PlantType::PotatoMine)] = LoadOrGenerateSpriteSheet(
        "assets/sprites/potato_sheet.png", "assets/sprites/potato.png", GeneratePotatoSprite);

    zombieSprites_[static_cast<std::size_t>(ZombieType::Villager)] = LoadOrGenerateSpriteSheet(
        "assets/sprites/villager_sheet.png", "assets/sprites/villager.png", GenerateVillagerSprite);
    zombieSprites_[static_cast<std::size_t>(ZombieType::AxeThrower)] = LoadOrGenerateSpriteSheet(
        "assets/sprites/axethrower_sheet.png", "assets/sprites/axethrower.png", GenerateAxeThrowerSprite);
    zombieSprites_[static_cast<std::size_t>(ZombieType::Chainsaw)] = LoadOrGenerateSpriteSheet(
        "assets/sprites/chainsaw_sheet.png", "assets/sprites/chainsaw.png", GenerateChainsawSprite);

    heroSprites_[static_cast<std::size_t>(HeroType::Grenadier)] = LoadOrGenerateSpriteSheet(
        "assets/sprites/grenadier_sheet.png", "assets/sprites/grenadier.png", GenerateGrenadierSprite);
    heroSprites_[static_cast<std::size_t>(HeroType::Archer)] = LoadOrGenerateSpriteSheet(
        "assets/sprites/archer_sheet.png", "assets/sprites/archer.png", GenerateArcherSprite);
    heroSprites_[static_cast<std::size_t>(HeroType::Defender)] = LoadOrGenerateSpriteSheet(
        "assets/sprites/defender_sheet.png", "assets/sprites/defender.png", GenerateDefenderSprite);

    hitFlashShader_ = LoadShaderFromMemory(nullptr, kHitFlashFragmentShader);
    LoadUiFont();
    loaded_ = true;
}

void AssetManager::LoadUiFont() {
    const char* fontCandidates[]{
        "assets/fonts/game_font.ttf",
        "C:/Windows/Fonts/segoeuib.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arialbd.ttf",
    };

    for (const char* candidate : fontCandidates) {
        std::string resolved = (candidate[1] == ':') ? (FileExists(candidate) ? candidate : "") : ResolveAssetPath(candidate);
        if (!resolved.empty()) {
            Font font = LoadFontEx(resolved.c_str(), 32, nullptr, 0);
            if (font.texture.id > 0) {
                SetTextureFilter(font.texture, TEXTURE_FILTER_BILINEAR);
                uiFont_ = font;
                ownsUiFont_ = true;
                return;
            }
        }
    }

    uiFont_ = GetFontDefault();
    ownsUiFont_ = false;
}

void AssetManager::Unload() {
    if (!loaded_) {
        return;
    }

    auto unloadTex = [](Texture2D& tex) {
        if (tex.id > 0) {
            UnloadTexture(tex);
            tex = Texture2D{};
        }
    };

    unloadTex(backgroundTexture_);
    unloadTex(glowTexture_);
    unloadTex(shadowTexture_);

    auto unloadSheet = [&](SpriteSheet& sheet) {
        unloadTex(sheet.texture);
        sheet = SpriteSheet{};
    };

    for (SpriteSheet& sheet : plantSprites_) {
        unloadSheet(sheet);
    }
    for (SpriteSheet& sheet : zombieSprites_) {
        unloadSheet(sheet);
    }
    for (SpriteSheet& sheet : heroSprites_) {
        unloadSheet(sheet);
    }
    if (hitFlashShader_.id > 0) {
        UnloadShader(hitFlashShader_);
        hitFlashShader_ = Shader{};
    }
    if (ownsUiFont_ && uiFont_.texture.id > 0) {
        UnloadFont(uiFont_);
        uiFont_ = Font{};
        ownsUiFont_ = false;
    }

    loaded_ = false;
}

Texture2D AssetManager::LoadOrGenerateTexture(const char* filename, Texture2D (*generator)()) {
    const std::string resolved = ResolveAssetPath(filename);
    if (!resolved.empty()) {
        Texture2D tex = LoadTexture(resolved.c_str());
        if (tex.id > 0) {
            SetTextureFilter(tex, TEXTURE_FILTER_BILINEAR);
            return tex;
        }
    }
    return generator();
}

SpriteSheet AssetManager::LoadOrGenerateSpriteSheet(const char* sheetFilename, const char* singleFilename,
                                                    Texture2D (*generator)()) {
    const std::string resolvedSheet = ResolveAssetPath(sheetFilename);
    if (!resolvedSheet.empty()) {
        Texture2D tex = LoadTexture(resolvedSheet.c_str());
        if (tex.id > 0) {
            SetTextureFilter(tex, TEXTURE_FILTER_BILINEAR);
            constexpr int rows = 3;
            const int frameHeight = tex.height / rows;
            const int columns = (frameHeight > 0) ? std::max(1, tex.width / frameHeight) : 1;
            return SpriteSheet{tex, columns, rows, true};
        }
    }

    Texture2D fallbackTex = LoadOrGenerateTexture(singleFilename, generator);
    return SpriteSheet{fallbackTex, 1, 1, false};
}

const Texture2D& AssetManager::GetBackgroundTexture() const {
    return backgroundTexture_;
}

const Texture2D& AssetManager::GetGlowTexture() const {
    return glowTexture_;
}

const Texture2D& AssetManager::GetShadowTexture() const {
    return shadowTexture_;
}

const Texture2D& AssetManager::GetPlantTexture(PlantType type) const {
    return GetPlantSprite(type).texture;
}

const Texture2D& AssetManager::GetZombieTexture(ZombieType type) const {
    return GetZombieSprite(type).texture;
}

const Texture2D& AssetManager::GetHeroTexture(HeroType type) const {
    return GetHeroSprite(type).texture;
}

const SpriteSheet& AssetManager::GetPlantSprite(PlantType type) const {
    const auto index = static_cast<std::size_t>(type);
    if (index < plantSprites_.size()) {
        return plantSprites_[index];
    }
    return plantSprites_[0];
}

const SpriteSheet& AssetManager::GetZombieSprite(ZombieType type) const {
    const auto index = static_cast<std::size_t>(type);
    if (index < zombieSprites_.size()) {
        return zombieSprites_[index];
    }
    return zombieSprites_[0];
}

const SpriteSheet& AssetManager::GetHeroSprite(HeroType type) const {
    const auto index = static_cast<std::size_t>(type);
    if (index < heroSprites_.size()) {
        return heroSprites_[index];
    }
    return heroSprites_[0];
}

const Shader& AssetManager::GetHitFlashShader() const {
    return hitFlashShader_;
}

bool AssetManager::HasHitFlashShader() const {
    return hitFlashShader_.id > 0;
}

const Font& AssetManager::GetUiFont() const {
    return uiFont_;
}

void AdvanceAnimation(AnimState& currentState, int& frameIndex, float& frameTimer, AnimState nextState, float dt,
                      float frameDuration) {
    if (nextState != currentState) {
        currentState = nextState;
        frameIndex = 0;
        frameTimer = 0.0f;
    }
    if (frameDuration <= 0.0f || dt <= 0.0f) {
        return;
    }
    frameTimer += dt;
    while (frameTimer >= frameDuration) {
        frameTimer -= frameDuration;
        ++frameIndex;
    }
}

Rectangle GetSpriteSourceRect(const SpriteSheet& sheet, AnimState state, int frameIndex) {
    if (!sheet.isSheet || (sheet.columns <= 1 && sheet.rows <= 1)) {
        return Rectangle{0.0f, 0.0f, static_cast<float>(sheet.texture.width), static_cast<float>(sheet.texture.height)};
    }

    const int rows = std::max(1, sheet.rows);
    const int cols = std::max(1, sheet.columns);
    const int row = std::clamp(static_cast<int>(state), 0, rows - 1);
    const int col = (frameIndex >= 0) ? (frameIndex % cols) : 0;
    const float frameW = static_cast<float>(sheet.texture.width) / static_cast<float>(cols);
    const float frameH = static_cast<float>(sheet.texture.height) / static_cast<float>(rows);
    return Rectangle{static_cast<float>(col) * frameW, static_cast<float>(row) * frameH, frameW, frameH};
}

void DrawEntitySprite(const SpriteSheet& sheet, AnimState state, int frameIndex, Rectangle dest, Vector2 origin,
                      float rotation, Color tint) {
    const Rectangle src = GetSpriteSourceRect(sheet, state, frameIndex);
    DrawTexturePro(sheet.texture, src, dest, origin, rotation, tint);
}

void DrawUiText(const Font& font, const char* text, float x, float y, float fontSize, Color color) {
    DrawTextEx(font, text, Vector2{x, y}, fontSize, 0.5f, color);
}

float MeasureUiTextWidth(const Font& font, const char* text, float fontSize) {
    return MeasureTextEx(font, text, fontSize, 0.5f).x;
}

void DrawContactShadow(const AssetManager& assets, Vector2 position, float radiusX, float radiusY,
                       unsigned char alpha) {
    const Texture2D& tex = assets.GetShadowTexture();
    const Rectangle src{0.0f, 0.0f, static_cast<float>(tex.width), static_cast<float>(tex.height)};
    const Rectangle dst{position.x, position.y, radiusX * 2.0f, radiusY * 2.0f};
    const Vector2 origin{radiusX, radiusY};
    DrawTexturePro(tex, src, dst, origin, 0.0f, Color{255, 255, 255, alpha});
}

void DrawAdditiveGlow(const AssetManager& assets, Vector2 center, float radius, Color color) {
    const Texture2D& tex = assets.GetGlowTexture();
    const Rectangle src{0.0f, 0.0f, static_cast<float>(tex.width), static_cast<float>(tex.height)};
    const Rectangle dst{center.x, center.y, radius * 2.0f, radius * 2.0f};
    const Vector2 origin{radius, radius};
    DrawTexturePro(tex, src, dst, origin, 0.0f, color);
}

void DrawBattlefieldBackdrop(const AssetManager& assets) {
    const Texture2D& bg = assets.GetBackgroundTexture();
    const Rectangle src{0.0f, 0.0f, static_cast<float>(bg.width), static_cast<float>(bg.height)};
    const Rectangle dst{0.0f, 0.0f, static_cast<float>(Config::ScreenWidth), static_cast<float>(Config::ScreenHeight)};
    DrawTexturePro(bg, src, dst, Vector2{0.0f, 0.0f}, 0.0f, WHITE);
}

void DrawManorHouseBackdrop(const AssetManager& assets, float timeSeconds) {
    const int hx = static_cast<int>(Config::HouseBounds.x);
    const int hy = static_cast<int>(Config::HouseBounds.y);
    const int hw = static_cast<int>(Config::HouseBounds.width);
    const int hh = static_cast<int>(Config::HouseBounds.height);

    // 1. Stone chimney rising behind the roof on the left
    DrawRectangle(hx + 18, hy - 2, 34, 42, Color{44, 42, 44, 255});
    DrawRectangleLines(hx + 18, hy - 2, 34, 42, Color{24, 22, 24, 255});
    DrawRectangle(hx + 14, hy - 2, 42, 8, Color{58, 54, 54, 255});
    // Subtle hearth smoke wisps
    for (int s = 0; s < 3; ++s) {
        const float phase = std::fmod(timeSeconds * 0.45f + static_cast<float>(s) * 0.33f, 1.0f);
        const float sx = static_cast<float>(hx + 35) - phase * 18.0f + std::sin(timeSeconds * 2.0f + static_cast<float>(s)) * 4.0f;
        const float sy = static_cast<float>(hy - 6) - phase * 24.0f;
        const unsigned char alpha = static_cast<unsigned char>((1.0f - phase) * 58.0f);
        DrawCircleV(Vector2{sx, sy}, 7.0f + phase * 8.0f, Color{140, 148, 156, alpha});
    }

    // 2. Main Tudor / Manor timber-and-plaster facade
    DrawRectangleGradientH(hx, hy + 46, hw, hh - 46, Color{26, 21, 19, 255}, Color{46, 37, 32, 255});

    // Subtle aged stone-and-plaster horizontal siding
    for (int y = hy + 56; y < Config::ScreenHeight - 62; y += 22) {
        DrawLine(hx, y, hx + hw, y, Color{20, 16, 15, 210});
        DrawLine(hx, y + 1, hx + hw, y + 1, Color{62, 50, 44, 65});
    }

    // Half-timbered vertical & diagonal Tudor cross-beams between floors
    const Color beamCol{48, 35, 27, 255};
    const Color beamEdge{22, 15, 12, 255};
    for (int y = hy + 135; y < Config::ScreenHeight - 80; y += 170) {
        DrawRectangle(hx, y, hw, 12, beamCol);
        DrawRectangleLines(hx, y, hw, 12, beamEdge);
        // Diagonal timber braces
        DrawLineEx(Vector2{static_cast<float>(hx + 16), static_cast<float>(y + 12)},
                   Vector2{static_cast<float>(hx + 64), static_cast<float>(y + 52)}, 6.0f, beamCol);
        DrawLineEx(Vector2{static_cast<float>(hx + hw - 22), static_cast<float>(y + 12)},
                   Vector2{static_cast<float>(hx + hw - 68), static_cast<float>(y + 52)}, 6.0f, beamCol);
    }

    // Heavy structural corner & front timber columns
    DrawRectangle(0, hy + 46, 16, hh - 46, Color{42, 30, 24, 255});
    DrawRectangle(196, hy + 46, 24, hh - 46, Color{54, 40, 31, 255});
    DrawRectangleLines(196, hy + 46, 24, hh - 46, Color{24, 17, 14, 255});

    // 3. Stone masonry foundation along the bottom + heavy oak front door
    DrawRectangle(hx, Config::ScreenHeight - 62, hw, 62, Color{46, 43, 42, 255});
    for (int x = hx; x < hx + hw; x += 32) {
        DrawRectangle(x + 2, Config::ScreenHeight - 60, 28, 26, Color{58, 54, 52, 255});
        DrawRectangleLines(x, Config::ScreenHeight - 62, 32, 30, Color{24, 22, 22, 255});
        DrawRectangleLines(x + 14, Config::ScreenHeight - 32, 32, 32, Color{24, 22, 22, 255});
    }

    // Iron-studded oak manor door at bottom-right of facade
    const Rectangle doorRect{138.0f, static_cast<float>(Config::ScreenHeight - 86), 48.0f, 86.0f};
    DrawRectangleRec(doorRect, Color{52, 34, 24, 255});
    DrawRectangle(static_cast<int>(doorRect.x) + 4, static_cast<int>(doorRect.y) + 4, 40, 78, Color{66, 44, 30, 255});
    DrawLine(static_cast<int>(doorRect.x) + 24, static_cast<int>(doorRect.y) + 4,
             static_cast<int>(doorRect.x) + 24, static_cast<int>(doorRect.y) + 82, Color{30, 20, 14, 255});
    DrawRectangle(static_cast<int>(doorRect.x) + 4, static_cast<int>(doorRect.y) + 22, 40, 6, Color{36, 38, 42, 255});
    DrawRectangle(static_cast<int>(doorRect.x) + 4, static_cast<int>(doorRect.y) + 58, 40, 6, Color{36, 38, 42, 255});
    DrawCircle(static_cast<int>(doorRect.x) + 36, static_cast<int>(doorRect.y) + 44, 3.0f, Color{192, 158, 84, 255});
    DrawRectangleLinesEx(doorRect, 2.0f, Color{26, 18, 14, 255});

    // 4. Pitched slate-shingle roof overhang at top of the manor
    const Vector2 roofPeak{static_cast<float>(hx), static_cast<float>(hy)};
    const Vector2 roofEaveRight{static_cast<float>(hx + hw + 14), static_cast<float>(hy + 50)};
    const Vector2 roofBaseLeft{static_cast<float>(hx), static_cast<float>(hy + 50)};
    DrawTriangle(roofPeak, roofBaseLeft, roofEaveRight, Color{28, 30, 36, 255});
    // Roof shingle tiers & rain-slicked ridge highlight
    for (int r = 1; r <= 3; ++r) {
        const float t = static_cast<float>(r) / 4.0f;
        const float ry = static_cast<float>(hy) + 50.0f * t;
        const float rxEnd = static_cast<float>(hx) + static_cast<float>(hw + 14) * t;
        DrawLineEx(Vector2{static_cast<float>(hx), ry}, Vector2{rxEnd, ry}, 1.5f, Color{46, 50, 58, 220});
    }
    DrawLineEx(roofPeak, roofEaveRight, 3.0f, Color{72, 76, 86, 255});
    // Heavy wooden fascia beam beneath eaves
    DrawRectangle(hx, hy + 46, hw + 10, 10, Color{42, 30, 24, 255});
    DrawRectangleLines(hx, hy + 46, hw + 10, 10, Color{22, 16, 14, 255});

    DrawRectangleLinesEx(Config::HouseBounds, 2.0f, Config::ColorHouseBorder);

    // 5. Warm glowing gothic/mullioned windows with wooden shutters & iron grates
    const float flicker = 0.86f + 0.14f * std::sin(timeSeconds * 6.5f);
    const unsigned char glowAlpha = static_cast<unsigned char>(205.0f * flicker);
    for (std::size_t i = 0; i < Config::HeroPositions.size(); ++i) {
        const float winY = Config::HeroPositions[i].y - 38.0f;
        const Rectangle windowFrame{24.0f, winY, 48.0f, 68.0f};

        // Wooden shutters flanking the window
        DrawRectangle(static_cast<int>(windowFrame.x) - 12, static_cast<int>(winY) + 2, 11, 64, Color{44, 31, 24, 255});
        DrawRectangleLines(static_cast<int>(windowFrame.x) - 12, static_cast<int>(winY) + 2, 11, 64, Color{22, 15, 12, 255});
        DrawRectangle(static_cast<int>(windowFrame.x + windowFrame.width) + 1, static_cast<int>(winY) + 2, 11, 64, Color{44, 31, 24, 255});
        DrawRectangleLines(static_cast<int>(windowFrame.x + windowFrame.width) + 1, static_cast<int>(winY) + 2, 11, 64, Color{22, 15, 12, 255});

        // Stone sill & arched header
        DrawRectangle(static_cast<int>(windowFrame.x) - 4, static_cast<int>(winY + windowFrame.height), 56, 6, Color{68, 62, 58, 255});
        DrawRectangleRec(windowFrame, Color{24, 18, 16, 255});
        DrawRectangleGradientV(static_cast<int>(windowFrame.x) + 4, static_cast<int>(windowFrame.y) + 4, 40, 60,
                               Color{250, 184, 88, glowAlpha}, Color{198, 108, 36, glowAlpha});
        // Mullions & iron grate
        DrawLine(static_cast<int>(windowFrame.x) + 24, static_cast<int>(windowFrame.y) + 4,
                 static_cast<int>(windowFrame.x) + 24, static_cast<int>(windowFrame.y) + 64, Color{32, 24, 20, 255});
        DrawLine(static_cast<int>(windowFrame.x) + 14, static_cast<int>(windowFrame.y) + 4,
                 static_cast<int>(windowFrame.x) + 14, static_cast<int>(windowFrame.y) + 64, Color{32, 24, 20, 175});
        DrawLine(static_cast<int>(windowFrame.x) + 34, static_cast<int>(windowFrame.y) + 4,
                 static_cast<int>(windowFrame.x) + 34, static_cast<int>(windowFrame.y) + 64, Color{32, 24, 20, 175});
        DrawLine(static_cast<int>(windowFrame.x) + 4, static_cast<int>(windowFrame.y) + 34,
                 static_cast<int>(windowFrame.x) + 44, static_cast<int>(windowFrame.y) + 34, Color{32, 24, 20, 255});
        DrawRectangleLinesEx(windowFrame, 2.0f, Color{78, 60, 48, 255});

        // Hanging iron lantern on the right timber column next to each hero
        const int lx = 192;
        const int ly = static_cast<int>(Config::HeroPositions[i].y) - 24;
        DrawLine(lx, ly - 8, lx + 12, ly - 8, Color{32, 34, 38, 255});
        DrawRectangle(lx - 4, ly - 4, 8, 11, Color{248, 184, 88, glowAlpha});
        DrawRectangleLines(lx - 4, ly - 4, 8, 11, Color{32, 34, 38, 255});
    }

    // Additive warm window & lantern light pools
    BeginBlendMode(BLEND_ADDITIVE);
    for (std::size_t i = 0; i < Config::HeroPositions.size(); ++i) {
        const Vector2 winCenter{48.0f, Config::HeroPositions[i].y};
        DrawAdditiveGlow(assets, winCenter, 130.0f, Color{255, 152, 58, static_cast<unsigned char>(76.0f * flicker)});
        const Vector2 lanternCenter{192.0f, Config::HeroPositions[i].y - 22.0f};
        DrawAdditiveGlow(assets, lanternCenter, 58.0f, Color{255, 168, 72, static_cast<unsigned char>(62.0f * flicker)});
    }
    EndBlendMode();
}

void DrawReinforcedWall(const AssetManager& assets, float wallHp, float wallMaxHp, float timeSeconds, bool shieldActive,
                        float shieldRemaining, const Font& uiFont) {
    const float hpRatio = (wallMaxHp > 0.0f) ? std::clamp(wallHp / wallMaxHp, 0.0f, 1.0f) : 0.0f;

    const int wx = static_cast<int>(Config::WallBounds.x);
    const int wy = static_cast<int>(Config::WallBounds.y);
    const int ww = static_cast<int>(Config::WallBounds.width);
    const int wh = static_cast<int>(Config::WallBounds.height);

    // Timber palisade core with gradient depth
    DrawRectangleGradientH(wx, wy, ww, wh, Color{54, 42, 34, 255}, Color{76, 62, 50, 255});

    // Vertical wooden beam seams
    DrawLine(wx + 12, wy, wx + 12, wy + wh, Color{34, 26, 22, 255});
    DrawLine(wx + 24, wy, wx + 24, wy + wh, Color{34, 26, 22, 255});

    // Sharpened top spikes on the barricade
    for (int sx = wx + 4; sx < wx + ww - 2; sx += 11) {
        DrawTriangle(Vector2{static_cast<float>(sx), static_cast<float>(wy - 11)},
                     Vector2{static_cast<float>(sx - 4), static_cast<float>(wy)},
                     Vector2{static_cast<float>(sx + 5), static_cast<float>(wy)}, Color{94, 86, 78, 255});
    }

    // Outer reinforced stone masonry blocks
    for (int y = wy; y < wy + wh; y += 36) {
        DrawRectangle(wx + ww - 15, y + 2, 13, 32, Color{82, 78, 74, 255});
        DrawRectangle(wx + ww - 15, y + 2, 13, 6, Color{106, 102, 96, 255});
        DrawRectangleLines(wx + ww - 15, y + 2, 13, 32, Color{40, 36, 34, 255});
    }

    // Iron reinforcement bands + metallic rivets
    for (int y = wy + 68; y < wy + wh - 40; y += 140) {
        DrawRectangle(wx + 1, y, ww - 2, 11, Color{48, 52, 58, 255});
        DrawRectangleLines(wx + 1, y, ww - 2, 11, Color{26, 28, 32, 255});
        DrawCircle(wx + 8, y + 5, 2.5f, Color{138, 144, 152, 255});
        DrawCircle(wx + ww - 8, y + 5, 2.5f, Color{138, 144, 152, 255});
    }

    // Progressive damage cracks as Wall HP drops
    if (hpRatio < 0.78f) {
        DrawLineEx(Vector2{static_cast<float>(wx + ww - 3), static_cast<float>(wy + 160)},
                   Vector2{static_cast<float>(wx + 12), static_cast<float>(wy + 195)}, 2.5f, Color{20, 14, 14, 255});
        DrawLineEx(Vector2{static_cast<float>(wx + 12), static_cast<float>(wy + 195)},
                   Vector2{static_cast<float>(wx + 22), static_cast<float>(wy + 225)}, 2.0f, Color{20, 14, 14, 255});
    }
    if (hpRatio < 0.52f) {
        DrawLineEx(Vector2{static_cast<float>(wx + ww - 2), static_cast<float>(wy + 340)},
                   Vector2{static_cast<float>(wx + 8), static_cast<float>(wy + 372)}, 3.0f, Color{16, 12, 12, 255});
        DrawLineEx(Vector2{static_cast<float>(wx + 8), static_cast<float>(wy + 372)},
                   Vector2{static_cast<float>(wx + 26), static_cast<float>(wy + 412)}, 2.5f, Color{16, 12, 12, 255});
    }
    if (hpRatio < 0.28f) {
        DrawLineEx(Vector2{static_cast<float>(wx + ww - 3), static_cast<float>(wy + 475)},
                   Vector2{static_cast<float>(wx + 10), static_cast<float>(wy + 510)}, 3.5f, Color{12, 8, 8, 255});
        DrawLineEx(Vector2{static_cast<float>(wx + ww - 6), static_cast<float>(wy + 95)},
                   Vector2{static_cast<float>(wx + 14), static_cast<float>(wy + 128)}, 3.0f, Color{12, 8, 8, 255});
    }

    DrawRectangleLinesEx(Config::WallBounds, 2.0f, Config::ColorWallBorder);

    // Mounted iron wall lanterns + additive warm pools
    const Vector2 topLantern{static_cast<float>(wx + ww / 2), static_cast<float>(wy + 36)};
    const Vector2 botLantern{static_cast<float>(wx + ww / 2), static_cast<float>(wy + wh - 36)};
    const float lanternPulse = 0.85f + 0.15f * std::sin(timeSeconds * 8.0f);

    DrawRectangle(static_cast<int>(topLantern.x) - 5, static_cast<int>(topLantern.y) - 7, 10, 14, Color{34, 34, 38, 255});
    DrawRectangle(static_cast<int>(botLantern.x) - 5, static_cast<int>(botLantern.y) - 7, 10, 14, Color{34, 34, 38, 255});
    DrawCircleV(topLantern, 4.5f, Color{255, 198, 92, 255});
    DrawCircleV(botLantern, 4.5f, Color{255, 198, 92, 255});

    BeginBlendMode(BLEND_ADDITIVE);
    const unsigned char lanternAlpha = static_cast<unsigned char>(115.0f * lanternPulse);
    DrawAdditiveGlow(assets, topLantern, 110.0f, Color{255, 152, 52, lanternAlpha});
    DrawAdditiveGlow(assets, botLantern, 110.0f, Color{255, 152, 52, lanternAlpha});

    if (shieldActive) {
        const float shieldPulse = 0.8f + 0.2f * std::sin(timeSeconds * 6.0f);
        for (int sy = wy + 60; sy < wy + wh - 40; sy += 110) {
            DrawAdditiveGlow(assets, Vector2{static_cast<float>(wx + ww / 2), static_cast<float>(sy)}, 115.0f,
                             Color{72, 212, 255, static_cast<unsigned char>(85.0f * shieldPulse)});
        }
    }
    EndBlendMode();

    // Active Defender Shield barrier outline
    if (shieldActive) {
        const float pulse = 0.5f + 0.5f * std::sin(timeSeconds * 6.0f);
        const Rectangle barrier{
            Config::WallBounds.x - 5.0f,
            Config::WallBounds.y - 4.0f,
            Config::WallBounds.width + 12.0f,
            Config::WallBounds.height + 8.0f,
        };
        const Color barrierFill{64, 184, 230, static_cast<unsigned char>(45.0f + pulse * 35.0f)};
        DrawRectangleRec(barrier, barrierFill);
        DrawRectangleLinesEx(barrier, 3.0f, Config::ColorShieldBarrier);
    }

    // Wall HP bar above the wall
    DrawRectangleRec(Config::WallHpBarBounds, Config::ColorWallHpBg);
    DrawRectangle(static_cast<int>(Config::WallHpBarBounds.x), static_cast<int>(Config::WallHpBarBounds.y),
                  static_cast<int>(Config::WallHpBarBounds.width * hpRatio),
                  static_cast<int>(Config::WallHpBarBounds.height), Config::ColorWallHpFill);
    DrawRectangleLinesEx(Config::WallHpBarBounds, 1.5f,
                         shieldActive ? Config::ColorShieldBarrier : Config::ColorWallBorder);

    char hpLabel[32];
    std::snprintf(hpLabel, sizeof(hpLabel), "%.0f/%.0f", wallHp, wallMaxHp);
    const float labelWidth = MeasureUiTextWidth(uiFont, hpLabel, 12.0f);
    const float labelX = Config::WallHpBarBounds.x + (Config::WallHpBarBounds.width - labelWidth) * 0.5f;
    DrawUiText(uiFont, hpLabel, labelX, Config::WallHpBarBounds.y + 1.0f, 12.0f, Config::ColorTextPrimary);

    if (shieldActive) {
        char shieldLabel[32];
        std::snprintf(shieldLabel, sizeof(shieldLabel), "SHIELD %.1fs", shieldRemaining);
        DrawUiText(uiFont, shieldLabel, Config::WallHpBarBounds.x + Config::WallHpBarBounds.width + 10.0f,
                   Config::WallHpBarBounds.y + 1.0f, 13.0f, Config::ColorShieldBarrier);
    }
}

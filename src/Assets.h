#pragma once

#include "raylib.h"
#include <array>
#include <cstddef>

enum class PlantType;
enum class ZombieType;
enum class HeroType;

enum class AnimState {
    Idle = 0,
    Walk,
    Attack
};

struct SpriteSheet {
    Texture2D texture{};
    int columns = 1;
    int rows = 1;
    bool isSheet = false;
};

class AssetManager {
public:
    AssetManager() = default;
    ~AssetManager() = default;

    AssetManager(const AssetManager&) = delete;
    AssetManager& operator=(const AssetManager&) = delete;

    void Load();
    void Unload();

    const Texture2D& GetBackgroundTexture() const;
    const Texture2D& GetGlowTexture() const;
    const Texture2D& GetShadowTexture() const;
    const Texture2D& GetPlantTexture(PlantType type) const;
    const Texture2D& GetZombieTexture(ZombieType type) const;
    const Texture2D& GetHeroTexture(HeroType type) const;
    const SpriteSheet& GetPlantSprite(PlantType type) const;
    const SpriteSheet& GetZombieSprite(ZombieType type) const;
    const SpriteSheet& GetHeroSprite(HeroType type) const;
    const Shader& GetHitFlashShader() const;
    bool HasHitFlashShader() const;
    const Font& GetUiFont() const;

private:
    Texture2D LoadOrGenerateTexture(const char* filename, Texture2D (*generator)());
    SpriteSheet LoadOrGenerateSpriteSheet(const char* sheetFilename, const char* singleFilename,
                                          Texture2D (*generator)());
    void LoadUiFont();

    Texture2D backgroundTexture_{};
    Texture2D glowTexture_{};
    Texture2D shadowTexture_{};
    std::array<SpriteSheet, 4> plantSprites_{};
    std::array<SpriteSheet, 3> zombieSprites_{};
    std::array<SpriteSheet, 3> heroSprites_{};
    Shader hitFlashShader_{};
    Font uiFont_{};
    bool ownsUiFont_ = false;
    bool loaded_ = false;
};

void AdvanceAnimation(AnimState& currentState, int& frameIndex, float& frameTimer, AnimState nextState, float dt,
                      float frameDuration);
Rectangle GetSpriteSourceRect(const SpriteSheet& sheet, AnimState state, int frameIndex);
void DrawEntitySprite(const SpriteSheet& sheet, AnimState state, int frameIndex, Rectangle dest, Vector2 origin,
                      float rotation, Color tint);

void DrawUiText(const Font& font, const char* text, float x, float y, float fontSize, Color color);
float MeasureUiTextWidth(const Font& font, const char* text, float fontSize);
void DrawContactShadow(const AssetManager& assets, Vector2 position, float radiusX, float radiusY,
                       unsigned char alpha = 140);
void DrawAdditiveGlow(const AssetManager& assets, Vector2 center, float radius, Color color);

void DrawBattlefieldBackdrop(const AssetManager& assets);
void DrawManorHouseBackdrop(const AssetManager& assets, float timeSeconds);
void DrawReinforcedWall(const AssetManager& assets, float wallHp, float wallMaxHp, float timeSeconds, bool shieldActive,
                        float shieldRemaining, const Font& uiFont);

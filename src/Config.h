#pragma once

#include "raylib.h"
#include <array>
#include <cstddef>

namespace Config {

// Window & Timing
inline constexpr int ScreenWidth = 1280;
inline constexpr int ScreenHeight = 720;
inline constexpr int TargetFPS = 60;
inline constexpr const char* WindowTitle = "Veggies vs. Zombies";

// Core Gameplay Constants
inline constexpr float WallMaxHP = 1000.0f;
inline constexpr float StartingWater = 100.0f;
inline constexpr float WaterRegenPerSec = 5.0f;
inline constexpr float DefaultPlantRadius = 24.0f;

// Wave Timing
inline constexpr float InitialWaveDelay = 1.5f;
inline constexpr float BetweenWaveDelay = 3.0f;

// Playfield Zone Bounds (1280x720 virtual resolution)
inline constexpr Rectangle HudBounds{0.0f, 0.0f, 1280.0f, 90.0f};
inline constexpr Rectangle HouseBounds{0.0f, 90.0f, 220.0f, 630.0f};
inline constexpr Rectangle WallBounds{220.0f, 110.0f, 40.0f, 560.0f};
inline constexpr Rectangle LawnBounds{260.0f, 110.0f, 960.0f, 560.0f};
inline constexpr float WallRightEdge = WallBounds.x + WallBounds.width;

// Defensive Wall HP Bar Bounds (positioned cleanly above the Wall)
inline constexpr Rectangle WallHpBarBounds{175.0f, 94.0f, 130.0f, 14.0f};

// Top HUD Card Layout Helpers (shared between input hit-testing and drawing, 1280px wide)
inline constexpr Rectangle GetWaterBoxRect() {
    return Rectangle{14.0f, 14.0f, 146.0f, 62.0f};
}

// HUD Plant Slot Layout Helper (shared between input hit-testing and drawing)
inline constexpr Rectangle GetPlantSlotRect(std::size_t index) {
    constexpr float plantSlotWidth = 112.0f;
    constexpr float plantSlotHeight = 62.0f;
    constexpr float plantSlotGap = 8.0f;
    constexpr float plantStartX = 170.0f;
    return Rectangle{
        plantStartX + static_cast<float>(index) * (plantSlotWidth + plantSlotGap),
        14.0f,
        plantSlotWidth,
        plantSlotHeight,
    };
}

// HUD Hero Skill Slot Layout Helper (shared between input hit-testing and drawing)
inline constexpr Rectangle GetHeroSlotRect(std::size_t index) {
    constexpr float heroSlotWidth = 118.0f;
    constexpr float heroSlotHeight = 62.0f;
    constexpr float heroSlotGap = 8.0f;
    constexpr float heroStartX = 654.0f;
    return Rectangle{
        heroStartX + static_cast<float>(index) * (heroSlotWidth + heroSlotGap),
        14.0f,
        heroSlotWidth,
        heroSlotHeight,
    };
}

inline constexpr Rectangle GetShovelRect() {
    return Rectangle{1036.0f, 14.0f, 64.0f, 62.0f};
}

inline constexpr Rectangle GetWaveBoxRect() {
    return Rectangle{1108.0f, 14.0f, 110.0f, 62.0f};
}

inline constexpr Rectangle GetPauseRect() {
    return Rectangle{1224.0f, 14.0f, 44.0f, 62.0f};
}

// Fixed Hero Spots inside the House (Grenadier, Archer, Defender)
inline constexpr std::array<Vector2, 3> HeroPositions{{
    {110.0f, 220.0f},
    {110.0f, 390.0f},
    {110.0f, 560.0f},
}};

inline constexpr std::array<const char*, 3> HeroNames{{
    "Grenadier",
    "Archer",
    "Defender",
}};

inline constexpr std::array<const char*, 3> HeroHotkeys{{
    "[1]",
    "[2]",
    "[3]",
}};

// Dark, Moody RE4-Inspired Palette
inline constexpr Color ColorBackground{16, 18, 20, 255};
inline constexpr Color ColorFogTint{24, 28, 30, 255};

inline constexpr Color ColorHouseFill{34, 30, 29, 255};
inline constexpr Color ColorHouseBorder{86, 74, 68, 255};
inline constexpr Color ColorHeroSpotFill{52, 46, 44, 255};
inline constexpr Color ColorHeroSpotBorder{138, 120, 102, 255};

inline constexpr Color ColorWallFill{62, 58, 56, 255};
inline constexpr Color ColorWallBorder{122, 114, 108, 255};
inline constexpr Color ColorWallHpBg{28, 22, 22, 255};
inline constexpr Color ColorWallHpFill{168, 46, 42, 255};

inline constexpr Color ColorLawnFill{24, 34, 27, 255};
inline constexpr Color ColorLawnGridHint{31, 44, 35, 255};
inline constexpr Color ColorLawnBorder{68, 92, 72, 255};

inline constexpr Color ColorHudBg{20, 22, 26, 255};
inline constexpr Color ColorHudBorder{74, 78, 86, 255};
inline constexpr Color ColorSlotBg{32, 36, 42, 255};
inline constexpr Color ColorSlotBorder{92, 98, 108, 255};
inline constexpr Color ColorSlotSelectedBg{46, 58, 52, 255};
inline constexpr Color ColorSlotSelectedBorder{114, 208, 134, 255};

inline constexpr Color ColorWaterAccent{74, 154, 196, 255};
inline constexpr Color ColorTextPrimary{224, 220, 212, 255};
inline constexpr Color ColorTextMuted{142, 140, 134, 255};
inline constexpr Color ColorAccentAmber{196, 148, 72, 255};
inline constexpr Color ColorWarningRed{204, 78, 74, 255};
inline constexpr Color ColorSlowTint{88, 204, 236, 255};

inline constexpr Color ColorHeroReadyBg{42, 48, 38, 255};
inline constexpr Color ColorHeroReadyBorder{218, 174, 88, 255};
inline constexpr Color ColorHeroReadyText{134, 224, 138, 255};
inline constexpr Color ColorShieldBarrier{82, 208, 246, 235};
inline constexpr Color ColorShieldBarrierFill{64, 184, 230, 62};

// Free Placement Preview Colors
inline constexpr Color ColorPreviewValid{60, 200, 95, 105};
inline constexpr Color ColorPreviewValidBorder{105, 240, 135, 215};
inline constexpr Color ColorPreviewInvalid{210, 55, 55, 105};
inline constexpr Color ColorPreviewInvalidBorder{245, 95, 95, 215};

} // namespace Config

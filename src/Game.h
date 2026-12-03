#pragma once

#include "Assets.h"
#include "Audio.h"
#include "Decals.h"
#include "Hero.h"
#include "Particles.h"
#include "Placement.h"
#include "Plant.h"
#include "Projectile.h"
#include "Weather.h"
#include "Zombie.h"
#include "raylib.h"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

enum class GameState {
    MainMenu = 0,
    Playing,
    Paused,
    GameOver
};

class Game {
public:
    Game();
    ~Game() = default;

    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;

    void Init();
    void StartNewRun();
    void Update(float dt);
    void Draw() const;
    void Shutdown();

private:
    void LoadGpuResources();
    void ResetRun(GameState targetState, bool resetWeather);
    void LoadBestWave();
    void SaveBestWave() const;
    void UpdateBestWave();

    void HandleInput();
    void StartNextWave(int waveNumber);
    void UpdateWaveSpawner(float dt);
    void SpawnWaveZombie();
    void UpdateProjectiles(float dt);
    void DetonateGrenade(const Projectile& grenade);
    Zombie* FindZombieById(std::uint32_t id);
    int FindHoveredPlantIndex(Vector2 mousePos) const;
    void CleanupDeadEntities();

    bool CanAfford(int cost) const;
    int GetDisplayedWater() const;

    void DrawWorld() const;
    void DrawSortedEntities() const;
    void DrawProjectiles() const;
    void DrawEffects() const;
    void DrawPlacementPreview() const;
    void DrawGrenadierAimingPreview() const;
    void DrawShovelPreview() const;
    void DrawHud() const;
    void DrawWaveBanner() const;
    void DrawDangerVignette() const;
    void DrawMainMenuOverlay() const;
    void DrawPauseOverlay() const;
    void DrawGameOverOverlay() const;

    struct RenderEntity {
        enum class Kind {
            Plant = 0,
            Zombie
        };
        Kind kind = Kind::Plant;
        std::size_t index = 0;
        float sortY = 0.0f;
    };

    PlacementSystem placement_;
    HeroManager heroes_;
    AssetManager assets_;
    AudioManager audio_;
    ParticleSystem particles_;
    DecalSystem decals_;
    WeatherSystem weather_;
    CameraShake cameraShake_;

    std::vector<Plant> plants_;
    std::vector<Zombie> zombies_;
    std::vector<Projectile> projectiles_;
    std::vector<ExplosionEffect> effects_;
    std::vector<WallHitEvent> wallHits_;
    mutable std::vector<RenderEntity> renderEntities_;
    std::optional<PlantType> selectedPlant_;
    bool grenadierAiming_ = false;
    bool shovelActive_ = false;
    float chainsawSparkTimer_ = 0.0f;

    RenderTexture2D worldTarget_{};
    RenderTexture2D screenTarget_{};
    Shader atmosphereShader_{};
    int timeLoc_ = -1;
    int resolutionLoc_ = -1;
    int shieldActiveLoc_ = -1;
    int explosionCountLoc_ = -1;
    int explosionsLoc_ = -1;
    int dynLightCountLoc_ = -1;
    int dynLightsLoc_ = -1;
    int dynLightColorsLoc_ = -1;
    int lightningFlashLoc_ = -1;
    bool gpuResourcesLoaded_ = false;

    std::uint32_t nextZombieId_ = 1;
    float elapsedTime_ = 0.0f;
    float wallHp_ = 0.0f;
    float wallMaxHp_ = 0.0f;
    float water_ = 0.0f;

    GameState state_ = GameState::MainMenu;
    int wave_ = 1;
    int bestWave_ = 0;
    bool newRecord_ = false;
    int zombiesRemainingToSpawn_ = 0;
    int spawnedInWave_ = 0;
    float spawnTimer_ = 0.0f;
    float spawnInterval_ = 2.0f;
    float waveDelayTimer_ = 0.0f;
    bool waveActive_ = false;
    bool bossSpawnedThisWave_ = false;

    std::string waveBannerText_;
    float waveBannerTimer_ = 0.0f;
    float waveBannerDuration_ = 2.5f;
};

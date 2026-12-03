#pragma once

#include "raylib.h"

class AudioManager {
public:
    AudioManager() = default;
    ~AudioManager() = default;

    AudioManager(const AudioManager&) = delete;
    AudioManager& operator=(const AudioManager&) = delete;

    void Init();
    void Shutdown();

    void Update(bool isPlaying, bool isPaused, bool hasLivingChainsaw, bool chainsawAttacking,
                bool lightningTriggered);

    void PlayEggplantShoot();
    void PlayCucumberShoot();
    void PlayPotatoMineExplosion();
    void PlayGrenadierExplosion();
    void PlayArrowWhistle();
    void PlayShieldActivate();
    void PlayThunder();

private:
    Sound LoadOrGenerateSound(const char* relativePath, Wave (*generator)());

    bool audioReady_ = false;
    bool loaded_ = false;

    Sound rainLoop_{};
    Sound thunder_{};
    Sound chainsawLoop_{};
    Sound eggplantShoot_{};
    Sound cucumberShoot_{};
    Sound explosionMine_{};
    Sound explosionGrenade_{};
    Sound arrowWhistle_{};
    Sound shieldActivate_{};
};

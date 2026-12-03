#include "Audio.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr unsigned int kSampleRate = 44100;
constexpr float kTwoPi = 6.28318530f;

std::string ResolveAudioPath(const char* relativePath) {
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

// Fast deterministic PRNG for procedural audio synthesis
struct SynthRng {
    std::uint32_t state = 0x12345678U;

    float NextFloat() {
        state = state * 1664525U + 1013904223U;
        return static_cast<float>((state >> 8) & 0x00FFFFFFU) / static_cast<float>(0x01000000U);
    }

    float NextSigned() {
        return NextFloat() * 2.0f - 1.0f;
    }
};

Wave CreateWaveFromSamples(const std::vector<float>& samples) {
    Wave wave{};
    wave.frameCount = static_cast<unsigned int>(samples.size());
    wave.sampleRate = kSampleRate;
    wave.sampleSize = 16;
    wave.channels = 1;

    auto* pcm = static_cast<std::int16_t*>(RL_MALLOC(samples.size() * sizeof(std::int16_t)));
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const float clamped = std::clamp(samples[i], -1.0f, 1.0f);
        pcm[i] = static_cast<std::int16_t>(clamped * 32767.0f);
    }
    wave.data = pcm;
    return wave;
}

void CrossfadeLoopEdges(std::vector<float>& samples, std::size_t fadeSamples) {
    if (samples.size() < fadeSamples * 2) {
        return;
    }
    const std::size_t n = samples.size();
    for (std::size_t i = 0; i < fadeSamples; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(fadeSamples);
        const float a = samples[i];
        const float b = samples[n - fadeSamples + i];
        samples[i] = a * t + b * (1.0f - t);
        samples[n - fadeSamples + i] = b * t + a * (1.0f - t);
    }
}

Wave GenerateRainLoopWave() {
    constexpr float duration = 4.0f;
    const std::size_t count = static_cast<std::size_t>(duration * kSampleRate);
    std::vector<float> samples(count, 0.0f);

    SynthRng rng{0xA511E9B3U};
    float b0 = 0.0f, b1 = 0.0f, b2 = 0.0f;
    float lp = 0.0f;
    float hpPrevIn = 0.0f, hpPrevOut = 0.0f;

    for (std::size_t i = 0; i < count; ++i) {
        const float white = rng.NextSigned();
        // 3-pole pink-ish filter for natural rain hiss
        b0 = 0.99765f * b0 + white * 0.0990460f;
        b1 = 0.96300f * b1 + white * 0.2965164f;
        b2 = 0.57000f * b2 + white * 1.0526913f;
        float pink = (b0 + b1 + b2 + white * 0.1848f) * 0.18f;

        // Gentle high-pass + low-pass band shaping
        hpPrevOut = 0.96f * (hpPrevOut + pink - hpPrevIn);
        hpPrevIn = pink;
        lp += (hpPrevOut - lp) * 0.28f;

        // Subtle random raindrop patter
        float drop = 0.0f;
        if (rng.NextFloat() < 0.0025f) {
            drop = rng.NextSigned() * 0.22f;
        }

        samples[i] = std::clamp(lp * 0.95f + drop, -0.85f, 0.85f);
    }

    CrossfadeLoopEdges(samples, kSampleRate / 10);
    return CreateWaveFromSamples(samples);
}

Wave GenerateThunderWave() {
    constexpr float duration = 2.8f;
    const std::size_t count = static_cast<std::size_t>(duration * kSampleRate);
    std::vector<float> samples(count, 0.0f);

    SynthRng rng{0x7712F401U};
    float lp1 = 0.0f;
    float lp2 = 0.0f;

    for (std::size_t i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float white = rng.NextSigned();

        // Sharp initial lightning crackle
        const float crackEnv = std::exp(-t * 14.0f);
        const float crack = white * crackEnv * 0.65f;

        // Deep rolling thunder rumble
        const float rumbleAttack = std::min(1.0f, t / 0.12f);
        const float rumbleDecay = std::exp(-t * 1.25f) * (0.78f + 0.22f * std::sin(t * 7.5f));
        lp1 += (white - lp1) * 0.025f;
        lp2 += (lp1 - lp2) * 0.018f;
        const float sub = std::sin(kTwoPi * 44.0f * t + lp2 * 6.0f) * 0.35f;
        const float rumble = (lp2 * 4.8f + sub) * rumbleAttack * rumbleDecay;

        const float tailFade = (t > duration - 0.3f) ? std::max(0.0f, (duration - t) / 0.3f) : 1.0f;
        samples[i] = std::clamp((crack + rumble) * tailFade * 0.95f, -1.0f, 1.0f);
    }

    return CreateWaveFromSamples(samples);
}

Wave GenerateChainsawLoopWave() {
    constexpr float duration = 1.0f;
    const std::size_t count = static_cast<std::size_t>(duration * kSampleRate);
    std::vector<float> samples(count, 0.0f);

    SynthRng rng{0xC4A15A07U};
    float phase1 = 0.0f;
    float phase2 = 0.0f;
    float lp = 0.0f;

    for (std::size_t i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        // Idle-to-rev engine flutter
        const float lfo = 1.0f + 0.08f * std::sin(kTwoPi * 12.0f * t) + 0.04f * std::sin(kTwoPi * 29.0f * t);
        const float freq = 72.0f * lfo;
        phase1 += freq / static_cast<float>(kSampleRate);
        if (phase1 >= 1.0f) phase1 -= 1.0f;
        phase2 += (freq * 2.01f) / static_cast<float>(kSampleRate);
        if (phase2 >= 1.0f) phase2 -= 1.0f;

        const float saw = (phase1 * 2.0f - 1.0f) * 0.55f + (phase2 * 2.0f - 1.0f) * 0.30f;
        const float grit = rng.NextSigned() * 0.28f;
        const float raw = saw + grit;
        lp += (raw - lp) * 0.25f;

        // Soft saturation
        samples[i] = std::tanh(lp * 2.2f) * 0.65f;
    }

    CrossfadeLoopEdges(samples, kSampleRate / 20);
    return CreateWaveFromSamples(samples);
}

Wave GenerateEggplantShootWave() {
    constexpr float duration = 0.18f;
    const std::size_t count = static_cast<std::size_t>(duration * kSampleRate);
    std::vector<float> samples(count, 0.0f);

    SynthRng rng{0xE66F1A71U};
    float phase = 0.0f;

    for (std::size_t i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float env = std::exp(-t * 24.0f);
        const float freq = 340.0f * std::exp(-t * 14.0f) + 95.0f;
        phase += kTwoPi * freq / static_cast<float>(kSampleRate);

        const float pop = std::sin(phase) * 0.78f;
        const float puff = rng.NextSigned() * std::exp(-t * 45.0f) * 0.32f;
        samples[i] = std::clamp((pop + puff) * env, -1.0f, 1.0f);
    }

    return CreateWaveFromSamples(samples);
}

Wave GenerateCucumberShootWave() {
    constexpr float duration = 0.16f;
    const std::size_t count = static_cast<std::size_t>(duration * kSampleRate);
    std::vector<float> samples(count, 0.0f);

    SynthRng rng{0xC0C0B341U};
    float hpIn = 0.0f, hpOut = 0.0f;
    float phase = 0.0f;

    for (std::size_t i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float env = std::exp(-t * 22.0f);

        const float white = rng.NextSigned();
        hpOut = 0.85f * (hpOut + white - hpIn);
        hpIn = white;

        const float chirpFreq = 820.0f - 480.0f * (t / duration);
        phase += kTwoPi * chirpFreq / static_cast<float>(kSampleRate);
        const float droplet = std::sin(phase) * 0.35f;

        samples[i] = std::clamp((hpOut * 0.65f + droplet) * env, -1.0f, 1.0f);
    }

    return CreateWaveFromSamples(samples);
}

Wave GenerateExplosionWave(float duration, float baseFreq, std::uint32_t seed) {
    const std::size_t count = static_cast<std::size_t>(duration * kSampleRate);
    std::vector<float> samples(count, 0.0f);

    SynthRng rng{seed};
    float lp = 0.0f;
    float phase = 0.0f;

    for (std::size_t i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float env = std::exp(-t * 4.5f);
        const float punchEnv = std::exp(-t * 18.0f);

        const float freq = baseFreq * std::exp(-t * 8.0f) + 28.0f;
        phase += kTwoPi * freq / static_cast<float>(kSampleRate);
        const float boom = std::sin(phase) * punchEnv * 0.85f;

        const float noise = rng.NextSigned();
        lp += (noise - lp) * (0.04f + 0.35f * punchEnv);
        const float blast = lp * env * 1.15f;

        const float tailFade = (t > duration - 0.1f) ? std::max(0.0f, (duration - t) / 0.1f) : 1.0f;
        samples[i] = std::tanh((boom + blast) * 1.35f) * tailFade * 0.92f;
    }

    return CreateWaveFromSamples(samples);
}

Wave GeneratePotatoMineExplosionWave() {
    return GenerateExplosionWave(0.85f, 130.0f, 0x907A7011U);
}

Wave GenerateGrenadierExplosionWave() {
    return GenerateExplosionWave(1.05f, 110.0f, 0x67E4AD02U);
}

Wave GenerateArrowWhistleWave() {
    constexpr float duration = 0.42f;
    const std::size_t count = static_cast<std::size_t>(duration * kSampleRate);
    std::vector<float> samples(count, 0.0f);

    SynthRng rng{0xA8804157U};
    float phase = 0.0f;
    float lp = 0.0f;

    for (std::size_t i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float u = t / duration;
        const float attack = std::min(1.0f, t / 0.03f);
        const float decay = std::pow(1.0f - u, 1.3f);
        const float env = attack * decay;

        // Classic bow twang + descending aerodynamic whistle
        const float freq = 1950.0f - 950.0f * u;
        phase += kTwoPi * freq / static_cast<float>(kSampleRate);
        const float whistle = std::sin(phase) * 0.42f + std::sin(phase * 2.0f) * 0.10f;

        const float wind = rng.NextSigned();
        lp += (wind - lp) * 0.35f;
        const float air = lp * 0.25f;

        samples[i] = std::clamp((whistle + air) * env * 0.85f, -1.0f, 1.0f);
    }

    return CreateWaveFromSamples(samples);
}

Wave GenerateShieldActivateWave() {
    constexpr float duration = 0.78f;
    const std::size_t count = static_cast<std::size_t>(duration * kSampleRate);
    std::vector<float> samples(count, 0.0f);

    float p1 = 0.0f, p2 = 0.0f, p3 = 0.0f;
    for (std::size_t i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kSampleRate);
        const float attack = std::min(1.0f, t / 0.04f);
        const float env = attack * std::exp(-t * 3.4f);

        const float sweep = 220.0f + 440.0f * (1.0f - std::exp(-t * 8.0f));
        p1 += kTwoPi * sweep / static_cast<float>(kSampleRate);
        p2 += kTwoPi * (sweep * 1.5f) / static_cast<float>(kSampleRate);
        p3 += kTwoPi * (sweep * 2.0f) / static_cast<float>(kSampleRate);

        const float chime = std::sin(p1) * 0.45f + std::sin(p2) * 0.30f + std::sin(p3) * 0.18f;
        samples[i] = std::clamp(chime * env * 0.9f, -1.0f, 1.0f);
    }

    return CreateWaveFromSamples(samples);
}

} // namespace

void AudioManager::Init() {
    if (loaded_) {
        return;
    }

    InitAudioDevice();
    audioReady_ = IsAudioDeviceReady();
    if (!audioReady_) {
        loaded_ = true;
        return;
    }

    rainLoop_ = LoadOrGenerateSound("assets/audio/rain_loop.wav", GenerateRainLoopWave);
    thunder_ = LoadOrGenerateSound("assets/audio/thunder.wav", GenerateThunderWave);
    chainsawLoop_ = LoadOrGenerateSound("assets/audio/chainsaw_loop.wav", GenerateChainsawLoopWave);
    eggplantShoot_ = LoadOrGenerateSound("assets/audio/eggplant_shoot.wav", GenerateEggplantShootWave);
    cucumberShoot_ = LoadOrGenerateSound("assets/audio/cucumber_shoot.wav", GenerateCucumberShootWave);
    explosionMine_ = LoadOrGenerateSound("assets/audio/explosion_mine.wav", GeneratePotatoMineExplosionWave);
    explosionGrenade_ = LoadOrGenerateSound("assets/audio/explosion_grenade.wav", GenerateGrenadierExplosionWave);
    arrowWhistle_ = LoadOrGenerateSound("assets/audio/arrow_whistle.wav", GenerateArrowWhistleWave);
    shieldActivate_ = LoadOrGenerateSound("assets/audio/shield_activate.wav", GenerateShieldActivateWave);

    SetSoundVolume(rainLoop_, 0.38f);
    SetSoundVolume(thunder_, 0.80f);
    SetSoundVolume(chainsawLoop_, 0.32f);
    SetSoundVolume(eggplantShoot_, 0.55f);
    SetSoundVolume(cucumberShoot_, 0.42f);
    SetSoundVolume(explosionMine_, 0.85f);
    SetSoundVolume(explosionGrenade_, 0.88f);
    SetSoundVolume(arrowWhistle_, 0.72f);
    SetSoundVolume(shieldActivate_, 0.78f);

    PlaySound(rainLoop_);
    loaded_ = true;
}

void AudioManager::Shutdown() {
    if (!loaded_) {
        return;
    }

    if (audioReady_) {
        auto unload = [](Sound& s) {
            if (s.frameCount > 0) {
                if (IsSoundPlaying(s)) {
                    StopSound(s);
                }
                UnloadSound(s);
                s = Sound{};
            }
        };

        unload(rainLoop_);
        unload(thunder_);
        unload(chainsawLoop_);
        unload(eggplantShoot_);
        unload(cucumberShoot_);
        unload(explosionMine_);
        unload(explosionGrenade_);
        unload(arrowWhistle_);
        unload(shieldActivate_);

        CloseAudioDevice();
        audioReady_ = false;
    }

    loaded_ = false;
}

Sound AudioManager::LoadOrGenerateSound(const char* relativePath, Wave (*generator)()) {
    const std::string resolved = ResolveAudioPath(relativePath);
    if (!resolved.empty()) {
        Sound s = LoadSound(resolved.c_str());
        if (s.frameCount > 0) {
            return s;
        }
    }

    Wave wave = generator();
    Sound s = LoadSoundFromWave(wave);
    UnloadWave(wave);
    return s;
}

void AudioManager::Update(bool isPlaying, bool isPaused, bool hasLivingChainsaw, bool chainsawAttacking,
                          bool lightningTriggered) {
    if (!audioReady_) {
        return;
    }

    // Continuous rain ambient (softer in menus/pause)
    SetSoundVolume(rainLoop_, (isPlaying && !isPaused) ? 0.38f : 0.20f);
    if (!IsSoundPlaying(rainLoop_)) {
        PlaySound(rainLoop_);
    }

    // Thunder synced with lightning flash
    if (lightningTriggered) {
        PlayThunder();
    }

    // Continuous Chainsaw motor sound while a Chainsaw zombie is active in battle
    if (isPlaying && !isPaused && hasLivingChainsaw) {
        SetSoundVolume(chainsawLoop_, chainsawAttacking ? 0.44f : 0.28f);
        SetSoundPitch(chainsawLoop_, chainsawAttacking ? 1.16f : 1.0f);
        if (!IsSoundPlaying(chainsawLoop_)) {
            PlaySound(chainsawLoop_);
        }
    } else {
        if (IsSoundPlaying(chainsawLoop_)) {
            StopSound(chainsawLoop_);
        }
    }
}

void AudioManager::PlayEggplantShoot() {
    if (!audioReady_) return;
    SetSoundPitch(eggplantShoot_, 0.94f + static_cast<float>(GetRandomValue(0, 12)) * 0.01f);
    PlaySound(eggplantShoot_);
}

void AudioManager::PlayCucumberShoot() {
    if (!audioReady_) return;
    SetSoundPitch(cucumberShoot_, 0.95f + static_cast<float>(GetRandomValue(0, 10)) * 0.01f);
    PlaySound(cucumberShoot_);
}

void AudioManager::PlayPotatoMineExplosion() {
    if (!audioReady_) return;
    SetSoundPitch(explosionMine_, 0.95f + static_cast<float>(GetRandomValue(0, 10)) * 0.01f);
    PlaySound(explosionMine_);
}

void AudioManager::PlayGrenadierExplosion() {
    if (!audioReady_) return;
    SetSoundPitch(explosionGrenade_, 0.94f + static_cast<float>(GetRandomValue(0, 12)) * 0.01f);
    PlaySound(explosionGrenade_);
}

void AudioManager::PlayArrowWhistle() {
    if (!audioReady_) return;
    SetSoundPitch(arrowWhistle_, 0.96f + static_cast<float>(GetRandomValue(0, 8)) * 0.01f);
    PlaySound(arrowWhistle_);
}

void AudioManager::PlayShieldActivate() {
    if (!audioReady_) return;
    PlaySound(shieldActivate_);
}

void AudioManager::PlayThunder() {
    if (!audioReady_) return;
    SetSoundPitch(thunder_, 0.90f + static_cast<float>(GetRandomValue(0, 20)) * 0.01f);
    PlaySound(thunder_);
}

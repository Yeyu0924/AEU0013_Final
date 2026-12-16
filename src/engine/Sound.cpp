#include "engine/Sound.hpp"

#include <raylib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace pz::Sound {
namespace {

constexpr unsigned int kSampleRate = 22050;
constexpr std::size_t kCueCount = 12U;
constexpr float kPi = 3.14159265358979323846f;

std::array<::Sound, kCueCount> gSounds{};
AudioSettings gSettings{};
bool gAudioReady = false;

struct CueProfile {
    float duration;
    float frequency;
    float noise;
    float modulation;
    float gain;
};

constexpr std::array<CueProfile, kCueCount> kProfiles = {{
    {0.045f, 1050.0f, 0.02f, 0.0f, 0.28f}, // UI click
    {0.110f, 620.0f, 0.22f, 0.4f, 0.30f},  // Card draw
    {0.145f, 390.0f, 0.30f, 0.8f, 0.34f},  // Card play
    {0.190f, 115.0f, 0.70f, 0.0f, 0.62f},  // Rifle
    {0.320f, 76.0f, 0.76f, 0.0f, 0.68f},   // Sniper
    {0.260f, 92.0f, 0.92f, 0.0f, 0.68f},   // Shotgun
    {0.240f, 1450.0f, 0.48f, 0.3f, 0.45f}, // Reload
    {0.520f, 58.0f, 1.00f, 0.0f, 0.76f},   // Explosion
    {0.720f, 2800.0f, 0.14f, 0.7f, 0.40f}, // Flashbang
    {0.180f, 205.0f, 0.58f, 0.0f, 0.48f},  // Armor hit
    {0.620f, 880.0f, 0.02f, 0.7f, 0.40f},  // Victory
    {0.100f, 180.0f, 0.12f, 0.0f, 0.35f}   // Error
}};

std::size_t EventIndex(SoundEvent event) {
    switch (event) {
        case SoundEvent::UiClick: return 0U;
        case SoundEvent::CardDraw: return 1U;
        case SoundEvent::CardPlay: return 2U;
        case SoundEvent::ShotRifle: return 3U;
        case SoundEvent::ShotSniper: return 4U;
        case SoundEvent::ShotShotgun: return 5U;
        case SoundEvent::Reload: return 6U;
        case SoundEvent::Explosion: return 7U;
        case SoundEvent::Flashbang: return 8U;
        case SoundEvent::ArmorHit: return 9U;
        case SoundEvent::Victory: return 10U;
        case SoundEvent::Error: return 11U;
    }
    return 11U;
}

std::uint32_t NextNoise(std::uint32_t& state) {
    state ^= state << 13U;
    state ^= state >> 17U;
    state ^= state << 5U;
    return state;
}

::Sound MakeSound(const CueProfile& profile, std::size_t cueIndex) {
    const unsigned int frameCount = static_cast<unsigned int>(
        std::max(1.0f, profile.duration * static_cast<float>(kSampleRate)));
    const std::size_t sampleCount = static_cast<std::size_t>(frameCount);
    auto* samples = static_cast<std::int16_t*>(MemAlloc(sampleCount * sizeof(std::int16_t)));
    if (samples == nullptr) return {};

    std::uint32_t noiseState = 0x9E3779B9U ^ static_cast<std::uint32_t>(cueIndex * 7919U);
    float phase = 0.0f;
    const float phaseStep = 2.0f * kPi * profile.frequency / static_cast<float>(kSampleRate);
    for (std::size_t index = 0; index < sampleCount; ++index) {
        const float t = static_cast<float>(index) / static_cast<float>(sampleCount);
        const float envelope = std::pow(std::max(0.0f, 1.0f - t),
                                        cueIndex == 1U || cueIndex == 2U ? 1.5f : 2.4f);
        const float noise = (static_cast<float>(NextNoise(noiseState) & 0xFFFFU) / 32767.5f) - 1.0f;
        float tone = std::sin(phase);
        if (cueIndex == 7U || cueIndex == 3U || cueIndex == 4U || cueIndex == 5U) {
            tone += 0.42f * std::sin(phase * 0.47f);
        }
        if (cueIndex == 8U) {
            tone = std::sin(phase + std::sin(t * 18.0f) * profile.modulation);
        } else if (cueIndex == 10U) {
            const float vibrato = std::sin(t * 12.0f) * 0.04f;
            tone = std::sin(phase * (1.0f + vibrato));
        }
        const float mixed = (tone * (1.0f - profile.noise) + noise * profile.noise) *
            envelope * profile.gain;
        const float bounded = std::clamp(mixed, -1.0f, 1.0f);
        samples[index] = static_cast<std::int16_t>(bounded * 32767.0f);
        phase += phaseStep;
    }

    Wave wave{};
    wave.frameCount = frameCount;
    wave.sampleRate = kSampleRate;
    wave.sampleSize = 16U;
    wave.channels = 1U;
    wave.data = samples;
    const ::Sound sound = LoadSoundFromWave(wave);
    UnloadWave(wave);
    return sound;
}

void ApplyVolume() {
    const float volume = gSettings.muted ? 0.0f
        : std::clamp(gSettings.masterVolume, 0.0f, 1.0f);
    for (::Sound& sound : gSounds) {
        if (sound.stream.buffer != nullptr) SetSoundVolume(sound, volume);
    }
}

} // namespace

bool init(const AudioSettings& settings) {
    setSettings(settings);
    if (gAudioReady && IsAudioDeviceReady()) return true;

    if (!IsAudioDeviceReady()) InitAudioDevice();
    if (!IsAudioDeviceReady()) {
        gAudioReady = false;
        return false;
    }

    gAudioReady = true;
    for (std::size_t index = 0; index < gSounds.size(); ++index) {
        gSounds[index] = MakeSound(kProfiles[index], index);
    }
    ApplyVolume();
    return true;
}

void shutdown() {
    for (::Sound& sound : gSounds) {
        if (sound.stream.buffer != nullptr) UnloadSound(sound);
        sound = {};
    }
    if (gAudioReady && IsAudioDeviceReady()) CloseAudioDevice();
    gAudioReady = false;
}

void setSettings(const AudioSettings& settings) {
    gSettings = settings;
    gSettings.masterVolume = std::clamp(gSettings.masterVolume, 0.0f, 1.0f);
    ApplyVolume();
}

void play(SoundEvent event) {
    if (!gAudioReady || !IsAudioDeviceReady() || gSettings.muted) return;
    ::Sound& sound = gSounds[EventIndex(event)];
    if (sound.stream.buffer == nullptr) return;
    SetSoundVolume(sound, std::clamp(gSettings.masterVolume, 0.0f, 1.0f));
    PlaySound(sound);
}

bool isReady() {
    return gAudioReady && IsAudioDeviceReady();
}

} // namespace pz::Sound

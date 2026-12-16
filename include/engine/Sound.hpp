#pragma once

#include "core/Types.hpp"

namespace pz::Sound {

// Initializes the audio device and synthesizes all cues from in-memory PCM.
bool init(const AudioSettings& settings);
void shutdown();
void setSettings(const AudioSettings& settings);
void play(SoundEvent event);
bool isReady();

} // namespace pz::Sound

#pragma once

#include "core/Types.hpp"

#include <filesystem>
#include <string>

namespace pz {

struct StorageResult {
    bool success = false;
    std::string message;

    explicit operator bool() const { return success; }
};

// Saves the resumable run state (seed, map, player, and run statistics).
StorageResult SaveGame(const GameState& state,
                       const std::filesystem::path& path = "save.dat");
StorageResult LoadGame(GameState& state,
                       const std::filesystem::path& path = "save.dat");

StorageResult SaveSettings(const AudioSettings& settings,
                           const std::filesystem::path& path = "settings.cfg");
StorageResult LoadSettings(AudioSettings& settings,
                           const std::filesystem::path& path = "settings.cfg");

} // namespace pz

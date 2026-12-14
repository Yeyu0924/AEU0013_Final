#include "engine/SelfTest.hpp"

#include "core/Rng.hpp"
#include "core/Storage.hpp"
#include "data/GameData.hpp"
#include "engine/DagMap.hpp"
#include "engine/DeckEngine.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace pz {
namespace {

void Require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

void TestRng() {
    Rng first("same-seed");
    Rng second("same-seed");
    for (int i = 0; i < 256; ++i) {
        Require(first.UniformInt(-100, 100) == second.UniformInt(-100, 100),
                "RNG must reproduce integer sequences for the same seed");
        Require(first.UniformFloat() == second.UniformFloat(),
                "RNG must reproduce float sequences for the same seed");
        Require(first.Chance(0.37) == second.Chance(0.37),
                "RNG must reproduce probability checks for the same seed");
    }
    Require(Rng::HashString("abc") == 0xE71FA2190541574BULL,
            "FNV-1a 64-bit test vector mismatch");
    Require(!first.Chance(0.0) && first.Chance(1.0), "chance boundary behavior is incorrect");

    std::vector<int> shuffledFirst{1, 2, 3, 4, 5, 6};
    std::vector<int> shuffledSecond = shuffledFirst;
    Rng shuffleRngFirst("shuffle-seed");
    Rng shuffleRngSecond("shuffle-seed");
    shuffleRngFirst.Shuffle(shuffledFirst);
    shuffleRngSecond.Shuffle(shuffledSecond);
    Require(shuffledFirst == shuffledSecond, "container shuffle must be deterministic");
    std::sort(shuffledFirst.begin(), shuffledFirst.end());
    Require(shuffledFirst == std::vector<int>({1, 2, 3, 4, 5, 6}),
            "container shuffle must preserve every item");

    const std::vector<int> values{1, 2, 3, 4, 5};
    Rng sampling("sample-seed");
    const auto sample = sampling.Sample(values, 3);
    Require(sample.size() == 3, "sample returned the wrong number of items");
    for (std::size_t i = 0; i < sample.size(); ++i) {
        for (std::size_t j = i + 1; j < sample.size(); ++j) {
            Require(sample[i] != sample[j], "sample must not contain duplicate items");
        }
    }
}

void TestDataAndDeck() {
    std::string error;
    Require(ValidateGameData(&error), "static data validation failed: " + error);
    Require(GetCardDefs().size() >= 24U && GetWeaponDefs().size() >= 8U &&
            GetPerkDefs().size() >= 12U && GetEventDefs().size() >= 8U,
            "one or more static data tables are below their minimum size");

    for (const ClassDef& classDef : GetClassDefs()) {
        const std::vector<CardInstance> starter = CreateStarterDeck(classDef.id, 100U);
        Require(starter.size() == 10U, "each class must create a ten-card starter deck");
        for (std::size_t i = 0; i < starter.size(); ++i) {
            Require(starter[i].uid == 100U + i && GetCardDef(starter[i].cardId) != nullptr,
                    "starter deck has an invalid UID or card reference");
        }
    }

    const CardDef* rifle = GetCardDef("rifle_burst");
    Require(rifle != nullptr, "starter card data is missing");
    CardInstance upgraded{7U, rifle->id, false};
    Require(UpgradeCard(upgraded) && upgraded.upgraded && !UpgradeCard(upgraded),
            "card upgrade should succeed once only");
    Require(GetEffectiveCardDef(*rifle, upgraded.upgraded).damage == rifle->damage + 3,
            "upgraded card values were not applied");

    std::vector<CardInstance> first = CreateStarterDeck(ClassId::Assault);
    std::vector<CardInstance> second = first;
    Rng firstRng("deck-shuffle-test");
    Rng secondRng("deck-shuffle-test");
    ShuffleCards(first, firstRng);
    ShuffleCards(second, secondRng);
    for (std::size_t i = 0; i < first.size(); ++i) {
        Require(first[i].uid == second[i].uid, "seeded Fisher-Yates shuffle is not repeatable");
    }

    DeckPile pile;
    pile.drawPile = {{1U, "rifle_burst", false}, {2U, "aimed_shot", false}};
    pile.discardPile = {{3U, "double_tap", false}};
    Rng drawRng("deck-draw-test");
    Require(DrawCards(pile, 4U, drawRng) == 3U && pile.hand.size() == 3U &&
            pile.drawPile.empty() && pile.discardPile.empty(),
            "draw should reshuffle discard and stop when all cards are held");
    Require(MoveCardToExhaust(pile, 0U) && pile.exhaustPile.size() == 1U,
            "card did not move to exhaust pile");
    Require(MoveCardToDiscard(pile, 0U) && pile.discardPile.size() == 1U,
            "card did not move to discard pile");
}

void TestDagMap() {
    for (int i = 0; i < 128; ++i) {
        const std::string seed = "dag-map-test-" + std::to_string(i);
        const DagMapData map = GenerateDagMap(seed);
        std::string error;
        Require(ValidateDagMap(map, &error), "generated map failed validation: " + error);
        Require(map.layerCount == 9, "map must use layers 0 through 8");
        Require(map.nodes.front().layer == 0, "first generated node must be on layer zero");
        Require(FindMapNode(map, map.currentNodeId) != nullptr, "current map node must exist");

        const DagMapData duplicate = GenerateDagMap(seed);
        Require(map.nodes.size() == duplicate.nodes.size(), "same seed changed map size");
        for (std::size_t node = 0; node < map.nodes.size(); ++node) {
            Require(map.nodes[node].type == duplicate.nodes[node].type &&
                    map.nodes[node].nextNodeIds == duplicate.nodes[node].nextNodeIds,
                    "same seed changed generated map contents");
        }
    }
}

void TestStorage() {
    const auto nonce = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    const std::filesystem::path directory = std::filesystem::temp_directory_path() /
        ("ProtocolZeroPhase1SelfTest_" + std::to_string(nonce));
    std::filesystem::create_directories(directory);
    const std::filesystem::path savePath = directory / "save.dat";
    const std::filesystem::path settingsPath = directory / "settings.cfg";

    GameState source;
    source.seed = "storage-test-seed";
    source.map = GenerateDagMap(source.seed);
    source.map.currentNodeId = source.map.nodes[2].id;
    source.map.nodes[2].visited = true;
    source.player.callsign = "TEST-01";
    source.player.hp = 53;
    source.player.money = 271;
    source.player.masterDeck.push_back({42U, "test-card", true});
    source.stats.kills = 9;
    source.stats.nodesCleared = 2;

    StorageResult result = SaveGame(source, savePath);
    Require(result.success, "save failed: " + result.message);
    GameState restored;
    result = LoadGame(restored, savePath);
    Require(result.success, "load failed: " + result.message);
    Require(restored.seed == source.seed && restored.map.nodes.size() == source.map.nodes.size(),
            "save/load did not preserve map data");
    Require(restored.map.currentNodeId == source.map.currentNodeId &&
            restored.player.callsign == source.player.callsign && restored.player.hp == source.player.hp &&
            restored.player.money == source.player.money && restored.player.masterDeck.size() == 1 &&
            restored.player.masterDeck[0].uid == 42U && restored.stats.kills == 9,
            "save/load did not preserve run progress");

    AudioSettings settings;
    settings.masterVolume = 0.42f;
    settings.muted = true;
    result = SaveSettings(settings, settingsPath);
    Require(result.success, "settings save failed: " + result.message);
    {
        std::ifstream settingsFile(settingsPath, std::ios::binary);
        std::string magic;
        std::getline(settingsFile, magic);
        Require(magic == "PZCFG", "settings file is missing its magic header");
    }
    AudioSettings restoredSettings;
    result = LoadSettings(restoredSettings, settingsPath);
    Require(result.success && restoredSettings.muted &&
            restoredSettings.masterVolume > 0.419f && restoredSettings.masterVolume < 0.421f,
            "settings round trip failed");

    {
        std::ofstream file(settingsPath, std::ios::binary | std::ios::trunc);
        file << "INVALID\nversion=1\nmaster_volume=0.5\nmuted=false\n";
    }
    restoredSettings = {true, 0.9f};
    result = LoadSettings(restoredSettings, settingsPath);
    Require(!result.success && restoredSettings.muted && restoredSettings.masterVolume == 0.9f,
            "invalid settings header should fail without changing settings");

    {
        std::fstream file(savePath, std::ios::binary | std::ios::in | std::ios::out);
        Require(static_cast<bool>(file), "could not open test save for corruption check");
        file.seekg(-1, std::ios::end);
        char byte = 0;
        file.read(&byte, 1);
        byte ^= 0x5A;
        file.seekp(-1, std::ios::end);
        file.write(&byte, 1);
    }
    GameState unchanged;
    unchanged.seed = "must-not-be-overwritten";
    result = LoadGame(unchanged, savePath);
    Require(!result.success && unchanged.seed == "must-not-be-overwritten",
            "corrupt save should fail without partially changing game state");

    std::error_code ignored;
    std::filesystem::remove(savePath, ignored);
    std::filesystem::remove(savePath.wstring() + L".tmp", ignored);
    std::filesystem::remove(settingsPath, ignored);
    std::filesystem::remove(settingsPath.wstring() + L".tmp", ignored);
    std::filesystem::remove(directory, ignored);
}

} // namespace

int RunSelfTests() {
    try {
        TestRng();
        TestDataAndDeck();
        TestDagMap();
        TestStorage();
        std::cout << "[PASS] RNG, data, deck, DAG map, and storage tests passed.\n";
        return 0;
    } catch (const std::exception& exception) {
        std::cerr << "[FAIL] " << exception.what() << '\n';
        return 1;
    }
}

} // namespace pz

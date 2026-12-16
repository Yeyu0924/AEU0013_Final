#include "engine/SelfTest.hpp"

#include "core/Rng.hpp"
#include "core/Storage.hpp"
#include "data/GameData.hpp"
#include "engine/CombatEngine.hpp"
#include "engine/DagMap.hpp"
#include "engine/DeckEngine.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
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
    for (const char* selfCardId : {"field_brace", "tactical_cover", "barricade",
                                   "shield_wall", "field_medic", "last_stand"}) {
        const CardDef* selfCard = GetCardDef(selfCardId);
        Require(selfCard != nullptr && selfCard->target == TargetType::Self,
                std::string("self-use card must not require an enemy target: ") + selfCardId);
    }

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

    DeckPile empty;
    Require(DrawCards(empty, 5U, drawRng) == 0U && empty.hand.empty(),
            "drawing from a fully empty deck must terminate without creating cards");
    Require(!MoveCard(empty, CardZone::Draw, 0U, CardZone::Hand),
            "moving from an empty pile must fail safely");

    DeckPile cycling;
    Rng cycleRng("draw-reshuffle-cycle");
    const std::vector<CardInstance> starter = CreateStarterDeck(ClassId::Recon);
    InitializeDeck(cycling, starter, cycleRng);
    for (int round = 0; round < 6; ++round) {
        Require(DrawCards(cycling, 5U, cycleRng) == 5U,
                "draw/discard cycle failed to reshuffle the discard pile");
        while (!cycling.hand.empty()) MoveCardToDiscard(cycling, 0U);
        const std::size_t total = cycling.drawPile.size() + cycling.hand.size() +
            cycling.discardPile.size() + cycling.exhaustPile.size();
        Require(total == starter.size(), "cards were lost during repeated reshuffle cycles");
    }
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
    source.player.masterDeck.push_back({42U, "rifle_burst", true});
    source.stats.kills = 9;
    source.stats.nodesCleared = 2;
    source.stats.pendingEliteDrawBonus = 1;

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
            restored.player.masterDeck[0].uid == 42U && restored.stats.kills == 9 &&
            restored.stats.pendingEliteDrawBonus == 1,
            "save/load did not preserve run progress");

    const auto bossNode = std::find_if(source.map.nodes.begin(), source.map.nodes.end(),
        [](const MapNode& node) { return node.type == NodeType::Boss; });
    Require(bossNode != source.map.nodes.end(), "storage test map is missing its boss");
    source.map.currentNodeId = bossNode->id;
    MapNode* completedBoss = FindMapNode(source.map, bossNode->id);
    completedBoss->visited = true;
    completedBoss->cleared = true;
    result = SaveGame(source, savePath);
    Require(result.success, "boss-completion save failed: " + result.message);
    GameState resumedBoss;
    result = LoadGame(resumedBoss, savePath);
    const MapNode* restoredBoss = FindMapNode(resumedBoss.map, resumedBoss.map.currentNodeId);
    Require(result.success && restoredBoss != nullptr && restoredBoss->type == NodeType::Boss &&
            restoredBoss->cleared,
            "save/load must preserve a completed boss node for correct resume handling");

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

EnemyInstance MakeTestEnemy(const std::string& defId) {
    const EnemyDef* def = GetEnemyDef(defId);
    Require(def != nullptr, "test enemy def missing: " + defId);
    EnemyInstance instance;
    instance.defId = def->id;
    instance.name = def->name;
    instance.hp = def->maxHp;
    instance.maxHp = def->maxHp;
    instance.armor = def->startArmor;
    instance.patternIndex = 0;
    if (!def->pattern.empty()) instance.currentIntent = def->pattern.front();
    return instance;
}

// A run state with a fixed fourteen-card master deck so combat tests can reason
// about exact hand sizes. The default player carries no weapon, perks or
// accessories, so card damage equals base damage and crits never trigger.
GameState MakeCombatTestState() {
    GameState state;
    state.player.masterDeck = {
        {1U, "rifle_burst", false},        {2U, "rifle_burst", false},
        {3U, "rifle_burst", false},        {4U, "aimed_shot", false},
        {5U, "aimed_shot", false},         {6U, "double_tap", false},
        {7U, "double_tap", false},         {8U, "scatter_blast", false},
        {9U, "field_brace", false},        {10U, "field_brace", false},
        {11U, "tactical_analysis", false}, {12U, "tactical_analysis", false},
        {13U, "quick_command", false},     {14U, "reload_drill", false},
    };
    return state;
}

void ResetCombatResources(GameState& state) {
    state.combat.ap = state.combat.maxAp;
    state.player.ammo = state.player.maxAmmo;
}

void TestCombat() {
    CombatEngine engine;

    // --- StartCombat: fresh encounter, deck, ammo and opening hand. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-start-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        CombatState& combat = state.combat;
        Require(combat.phase == CombatPhase::PlayerTurn && combat.turnNumber == 1 &&
                    combat.ap == combat.maxAp,
                "combat must start on player turn one with full AP");
        Require(state.player.ammo == state.player.maxAmmo,
                "ammo must refill to capacity at combat start");
        Require(combat.enemies.size() >= 1 && combat.enemies.size() <= 2,
                "normal combat must field one or two enemies");
        for (const EnemyInstance& enemy : combat.enemies) {
            Require(enemy.hp == enemy.maxHp && enemy.hp > 0 && enemy.patternIndex == 0,
                    "enemies must start alive at full HP with fresh patterns");
        }
        Require(combat.pile.hand.size() == 5, "opening hand must hold five cards");
        const std::size_t totalCards = combat.pile.hand.size() + combat.pile.drawPile.size() +
                                       combat.pile.discardPile.size() + combat.pile.exhaustPile.size();
        Require(totalCards == state.player.masterDeck.size(),
                "deck zones must conserve every card");
        Require(!CombatEngine::IsOver(combat) && CombatEngine::LivingEnemyCount(combat) >= 1,
                "fresh combat must not be over");
    }

    // --- StartCombat: boss and elite encounter composition. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-composition-test");
        engine.StartCombat(state, NodeType::Boss, rng);
        Require(state.combat.isBossBattle && state.combat.enemies.size() == 1 &&
                    state.combat.enemies[0].defId == "blackhawk_commander" &&
                    state.combat.enemies[0].hp == 210 && state.combat.enemies[0].armor == 24,
                "boss combat must field the Blackhawk Commander at full stats");

        state = MakeCombatTestState();
        engine.StartCombat(state, NodeType::Elite, rng);
        Require(state.combat.isEliteBattle && state.combat.enemies.size() == 2,
                "elite combat must field two enemies");
        for (const EnemyInstance& enemy : state.combat.enemies) {
            Require(enemy.defId == "shield_bearer" || enemy.defId == "support_gunner" ||
                        enemy.defId == "jammer",
                    "elite enemies must come from the elite pool");
        }
    }

    // --- Encounter HP, armor and intent pressure scale with route depth. ---
    {
        DagMapData generated = GenerateDagMap("combat-depth-scaling");
        int earlyNodeId = -1;
        int lateNodeId = -1;
        for (const MapNode& node : generated.nodes) {
            if (node.layer == 1 && earlyNodeId < 0) earlyNodeId = node.id;
            if (node.layer == 7 && lateNodeId < 0) lateNodeId = node.id;
        }
        Require(earlyNodeId >= 0 && lateNodeId >= 0, "test map is missing depth-scaling nodes");

        GameState early = MakeCombatTestState();
        early.map = generated;
        early.map.currentNodeId = earlyNodeId;
        GameState late = early;
        late.map.currentNodeId = lateNodeId;
        Rng earlyRng("same-encounter-depth");
        Rng lateRng("same-encounter-depth");
        engine.StartCombat(early, NodeType::Combat, earlyRng);
        engine.StartCombat(late, NodeType::Combat, lateRng);
        Require(early.combat.depth == 0 && late.combat.depth == 6,
                "combat depth must derive from the current map layer");
        Require(early.combat.enemies.size() == late.combat.enemies.size(),
                "same-seed encounter composition should be stable across depths");
        for (std::size_t index = 0; index < early.combat.enemies.size(); ++index) {
            const EnemyInstance& low = early.combat.enemies[index];
            const EnemyInstance& high = late.combat.enemies[index];
            Require(low.defId == high.defId && high.maxHp == low.maxHp + 18 &&
                    high.intentDamageBonus == 3 && high.armor >= low.armor,
                    "later route encounters must gain HP, armor, and intent damage");
        }

        GameState boss = MakeCombatTestState();
        boss.map = generated;
        const auto bossNode = std::find_if(boss.map.nodes.begin(), boss.map.nodes.end(),
            [](const MapNode& node) { return node.type == NodeType::Boss; });
        Require(bossNode != boss.map.nodes.end(), "test map is missing its boss node");
        boss.map.currentNodeId = bossNode->id;
        Rng bossRng("boss-depth-scaling");
        engine.StartCombat(boss, NodeType::Boss, bossRng);
        Require(boss.combat.enemies[0].maxHp == 245 &&
                boss.combat.enemies[0].intentDamageBonus == 4,
                "final-layer boss scaling must be applied");
    }

    // --- Opening hand size: perks, accessories and the elite-win bonus. ---
    {
        GameState state = MakeCombatTestState();
        state.player.perkIds = {"combat_focus", "quick_reflex"};           // FirstTurnDraw +1, +2
        state.player.accessoryIds = {"combat_stims", "quickdraw_holster"}; // draw bonus +1, +2
        Require(engine.OpeningHandSize(state) == 11,
                "FirstTurnDraw perks and accessories must enlarge the opening hand");

        CombatEngine withoutPerk;
        withoutPerk.GrantEliteWinDrawBonus(state);
        Require(withoutPerk.OpeningHandSize(state) == 11,
                "the elite bonus must require the elite_intelligence perk");

        state.player.perkIds.push_back("elite_intelligence");
        CombatEngine bonusEngine;
        bonusEngine.GrantEliteWinDrawBonus(state);
        Require(bonusEngine.OpeningHandSize(state) == 12,
                "elite_intelligence must add one opening-hand card");

        Rng rng("combat-elite-draw-test");
        bonusEngine.StartCombat(state, NodeType::Combat, rng);
        Require(state.combat.pile.hand.size() == 12,
                "the pending elite bonus must enlarge the opening hand");
        Require(bonusEngine.OpeningHandSize(state) == 11,
                "the elite bonus must be consumed once combat starts");
    }

    // --- Combat-start perks and accessories modify stats. ---
    {
        GameState state = MakeCombatTestState();
        state.player.accessoryIds = {"extended_mag"}; // ammo capacity +2
        state.player.armor = 4;
        state.player.perkIds = {"opening_cover"}; // +6 armor at combat start
        Rng rng("combat-start-perks-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        Require(state.player.ammo == 8, "extended_mag must raise ammo capacity to eight");
        Require(state.player.armor == 10, "opening_cover must add armor at combat start");
    }

    // --- PlayCard validation and selection handling. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-validate-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        CombatState& combat = state.combat;
        combat.pile.hand = {{1U, "rifle_burst", false}};

        Require(engine.PlayCard(state, 5, 0, rng) == CombatActionResult::Invalid,
                "an out-of-range hand index must be rejected");

        combat.ap = 0;
        Require(engine.PlayCard(state, 0, 0, rng) == CombatActionResult::Invalid,
                "a card costing more AP than available must be rejected");
        Require(combat.ap == 0 && combat.pile.hand.size() == 1,
                "a rejected card must not spend AP or leave the hand");

        combat.ap = 3;
        state.player.ammo = 0;
        Require(engine.PlayCard(state, 0, 0, rng) == CombatActionResult::Invalid,
                "a card costing more ammo than available must be rejected");
        state.player.ammo = 6;

        combat.enemies[0].hp = 0;
        Require(engine.PlayCard(state, 0, 0, rng) == CombatActionResult::Invalid,
                "single-target cards must not target dead enemies");
        combat.enemies[0].hp = combat.enemies[0].maxHp;

        // Selection survives a rejection but clears after a successful play.
        Require(engine.SelectCard(state, 0), "SelectCard must accept a valid hand index");
        Require(combat.selectedHandIndex == 0, "SelectCard must mark the card as selected");
        Require(!engine.SelectCard(state, 9), "SelectCard must reject an out-of-range index");
        Require(engine.PlayCard(state, 0, 0, rng) == CombatActionResult::CardPlayed,
                "a valid card play must succeed");
        Require(combat.selectedHandIndex == -1, "selection must clear after a successful play");
        Require(combat.pile.discardPile.size() == 1, "a played card must move to the discard pile");
        Require(combat.ap == 2 && state.player.ammo == 5, "card costs must be spent");

        combat.phase = CombatPhase::EnemyTurn;
        Require(engine.PlayCard(state, 0, 0, rng) == CombatActionResult::Invalid,
                "cards cannot be played outside the player turn");
        Require(!engine.SelectCard(state, 0), "SelectCard must fail outside the player turn");
    }

    // --- Self-use healing and armor cards require no enemy target. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-self-card-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        state.combat.enemies = {MakeTestEnemy("rifleman")};
        state.combat.pile.hand = {{1U, "field_medic", false}};
        state.player.hp = 50;
        Require(engine.PlayCard(state, 0U, 999U, rng) == CombatActionResult::CardPlayed &&
                    state.player.hp == 62,
                "self-healing cards must resolve without selecting an enemy");

        state.combat.pile.hand = {{2U, "field_brace", false}};
        state.player.armor = 0;
        Require(engine.PlayCard(state, 0U, 999U, rng) == CombatActionResult::CardPlayed &&
                    state.player.armor == 7,
                "self-armor cards must resolve without selecting an enemy");
    }

    // --- Damage math: base damage, armor, pierce, ArmorBreak, crit, multi-hit, Suppressed. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-damage-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        CombatState& combat = state.combat;

        // Plain attack: rifle_burst deals exactly its base damage.
        combat.enemies = {MakeTestEnemy("rifleman")};
        combat.pile.hand = {{1U, "rifle_burst", false}};
        ResetCombatResources(state);
        Require(engine.PlayCard(state, 0, 0, rng) == CombatActionResult::CardPlayed,
                "card play must succeed");
        Require(combat.enemies[0].hp == 30, "rifle_burst must deal exactly eight damage");

        // Armor absorbs damage before HP.
        combat.enemies = {MakeTestEnemy("shield_bearer")};
        combat.pile.hand = {{2U, "aimed_shot", false}};
        ResetCombatResources(state);
        Require(engine.PlayCard(state, 0, 0, rng) == CombatActionResult::CardPlayed,
                "card play must succeed");
        Require(combat.enemies[0].armor == 0 && combat.enemies[0].hp == 47,
                "armor must absorb the first six points of aimed_shot");

        // Ignore-armor attacks bypass armor entirely.
        combat.enemies = {MakeTestEnemy("shield_bearer")};
        combat.pile.hand = {{3U, "armor_piercer", false}};
        ResetCombatResources(state);
        Require(engine.PlayCard(state, 0, 0, rng) == CombatActionResult::CardPlayed,
                "card play must succeed");
        Require(combat.enemies[0].armor == 6 && combat.enemies[0].hp == 43,
                "armor_piercer must ignore armor");

        // ArmorBreak amplifies damage taken by 35%.
        combat.enemies = {MakeTestEnemy("rifleman")};
        combat.enemies[0].statuses = {{StatusType::ArmorBreak, 1, 2}};
        combat.pile.hand = {{4U, "rifle_burst", false}};
        ResetCombatResources(state);
        Require(engine.PlayCard(state, 0, 0, rng) == CombatActionResult::CardPlayed,
                "card play must succeed");
        Require(combat.enemies[0].hp == 28, "ArmorBreak must amplify rifle_burst to ten damage");

        // Guaranteed crit multiplies damage by 1.5.
        combat.enemies = {MakeTestEnemy("rifleman")};
        combat.pile.hand = {{5U, "execution_round", false}};
        ResetCombatResources(state);
        Require(engine.PlayCard(state, 0, 0, rng) == CombatActionResult::CardPlayed,
                "card play must succeed");
        Require(combat.enemies[0].hp == 11, "execution_round must crit for twenty-seven damage");

        // Multi-hit cards hit once per hit.
        combat.enemies = {MakeTestEnemy("rifleman")};
        combat.pile.hand = {{6U, "double_tap", false}};
        ResetCombatResources(state);
        Require(engine.PlayCard(state, 0, 0, rng) == CombatActionResult::CardPlayed,
                "card play must succeed");
        Require(combat.enemies[0].hp == 26 && state.player.ammo == 4,
                "double_tap must deal six damage twice for two ammo");

        // Player Suppressed reduces outgoing damage by 30%.
        combat.enemies = {MakeTestEnemy("rifleman")};
        combat.playerStatuses = {{StatusType::Suppressed, 1, 1}};
        combat.pile.hand = {{7U, "rifle_burst", false}};
        ResetCombatResources(state);
        Require(engine.PlayCard(state, 0, 0, rng) == CombatActionResult::CardPlayed,
                "card play must succeed");
        Require(combat.enemies[0].hp == 33, "Suppressed must reduce rifle_burst to five damage");
    }

    // --- AllEnemies cards hit every living enemy and skip the dead. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-aoe-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        CombatState& combat = state.combat;
        combat.enemies = {MakeTestEnemy("rifleman"), MakeTestEnemy("scout_sniper")};
        combat.pile.hand = {{1U, "scatter_blast", false}};
        ResetCombatResources(state);
        Require(engine.PlayCard(state, 0, 99, rng) == CombatActionResult::CardPlayed,
                "AllEnemies cards must ignore the target index");
        Require(combat.enemies[0].hp == 23 && combat.enemies[1].hp == 17,
                "scatter_blast must hit every living enemy three times");

        combat.enemies[1].hp = 0;
        combat.pile.hand = {{2U, "scatter_blast", false}};
        ResetCombatResources(state);
        Require(engine.PlayCard(state, 0, 0, rng) == CombatActionResult::CardPlayed,
                "card play must succeed");
        Require(combat.enemies[0].hp == 8 && combat.enemies[1].hp == 0,
                "AllEnemies damage must skip dead enemies");
    }

    // --- QuickShot: AP/ammo costs, weapon damage, and critical hits. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-quickshot-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        CombatState& combat = state.combat;
        combat.enemies = {MakeTestEnemy("rifleman")};

        Require(engine.QuickShot(state, 0, rng) == CombatActionResult::QuickShot,
                "quick shot must succeed");
        Require(combat.enemies[0].hp == 36 && state.player.ammo == 5,
                "quick shot must deal two damage for one ammo");
        Require(combat.ap == 2, "quick shot must spend one AP");

        state.player.weaponId = "sniper_50cal";
        state.player.perkIds.assign(20U, "deadeye"); // Clamp the test crit chance to 100%.
        Require(engine.QuickShot(state, 0, rng) == CombatActionResult::QuickShot &&
                    combat.enemies[0].hp == 15 && state.player.ammo == 4 && combat.ap == 1,
                "quick shot must include weapon damage and apply a critical hit");

        combat.enemies[0].hp = 0;
        Require(engine.QuickShot(state, 0, rng) == CombatActionResult::Invalid,
                "quick shot must reject dead targets");
        Require(engine.QuickShot(state, 3, rng) == CombatActionResult::Invalid,
                "quick shot must reject missing targets");
        combat.enemies[0].hp = 1;
        state.player.ammo = 0;
        Require(engine.QuickShot(state, 0, rng) == CombatActionResult::Invalid,
                "quick shot must require ammo");

        state.player.ammo = 1;
        combat.ap = 0;
        Require(engine.QuickShot(state, 0, rng) == CombatActionResult::Invalid &&
                    state.player.ammo == 1,
                "quick shot must reject insufficient AP without spending ammo");
        combat.ap = 1;
        Require(engine.QuickShot(state, 0, rng) == CombatActionResult::Victory,
                "a killing quick shot must end the combat");
        Require(combat.phase == CombatPhase::Victory && CombatEngine::IsOver(combat),
                "victory must set the combat phase");
    }

    // --- Quick reload and the four tactical consumable effects. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-supply-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        CombatState& combat = state.combat;
        combat.enemies = {MakeTestEnemy("rifleman")};
        state.player.ammo = 0;
        Require(engine.Reload(state) == CombatActionResult::Reloaded && state.player.ammo == 6 &&
                    combat.ap == 2,
                "quick reload must refill ammo for one AP");
        combat.ap = 0;
        state.player.ammo = 0;
        Require(engine.Reload(state) == CombatActionResult::Invalid && state.player.ammo == 0,
                "quick reload must reject insufficient AP");

        state.player.hp = 50;
        state.player.maxArmor = 20;
        state.player.armor = 0;
        state.player.consumables = {"medkit", "armor_plate"};
        Require(engine.UseConsumable(state, 0) == CombatActionResult::ConsumableUsed &&
                    state.player.hp == 75 && state.player.consumables.size() == 1,
                "medkit must heal and be consumed");
        Require(engine.UseConsumable(state, 0) == CombatActionResult::ConsumableUsed &&
                    state.player.armor == 18 && state.player.consumables.empty(),
                "armor plate must restore armor and be consumed");

        combat.enemies = {MakeTestEnemy("shield_bearer")};
        state.player.consumables = {"frag_grenade_item"};
        Require(engine.UseConsumable(state, 0) == CombatActionResult::ConsumableUsed &&
                    combat.enemies[0].armor == 0 && combat.enemies[0].hp == 41 &&
                    state.player.consumables.empty(),
                "frag grenade must deal AoE damage through armor and be consumed");

        combat.enemies = {MakeTestEnemy("scout_sniper")};
        combat.enemies[0].patternIndex = 1;
        combat.enemies[0].currentIntent = GetEnemyDef("scout_sniper")->pattern[1];
        combat.enemies[0].isCharging = true;
        state.player.hp = state.player.maxHp;
        state.player.armor = 0;
        state.player.consumables = {"flashbang_item"};
        Require(engine.UseConsumable(state, 0) == CombatActionResult::ConsumableUsed &&
                    !combat.enemies[0].isCharging,
                "flashbang must interrupt a charge immediately");
        Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded &&
                    state.player.hp == state.player.maxHp && combat.enemies[0].patternIndex == 2,
                "flashbang must make the enemy skip its next action");

        combat.enemies = {MakeTestEnemy("rifleman")};
        combat.enemies[0].hp = 10;
        state.player.consumables = {"frag_grenade_item"};
        Require(engine.UseConsumable(state, 0) == CombatActionResult::Victory &&
                    combat.phase == CombatPhase::Victory,
                "lethal consumable damage must end combat immediately");
    }

    // --- EndTurn: hand discard, enemy intents, pattern cycling, new turn. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-endturn-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        CombatState& combat = state.combat;
        // rifleman pattern: Attack 8, Attack 8, Defend 5.
        combat.enemies = {MakeTestEnemy("rifleman")};

        Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded,
                "EndTurn must resolve the enemy turn");
        Require(combat.pile.hand.size() == 5 && combat.pile.discardPile.size() == 5,
                "the hand must be discarded and a fresh five-card hand drawn");
        Require(state.player.armor == 2 && state.player.hp == 80,
                "the first rifleman attack must be fully absorbed by armor");
        Require(combat.enemies[0].patternIndex == 1, "enemy pattern must advance after acting");
        Require(combat.turnNumber == 2 && combat.ap == 3, "a new player turn must restore AP");
        Require(state.stats.turnsTaken == 1, "EndTurn must count the turn");

        Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded,
                "EndTurn must resolve the enemy turn");
        Require(state.player.armor == 0 && state.player.hp == 74,
                "the second attack must deal six damage through remaining armor");

        // Third intent is Defend: the enemy gains armor instead of attacking.
        Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded,
                "EndTurn must resolve the enemy turn");
        Require(combat.enemies[0].armor == 5 && state.player.hp == 74,
                "Defend intent must grant armor instead of attacking");
        Require(combat.enemies[0].patternIndex == 0, "pattern must wrap around");
    }

    // --- HeavyCharge: charging does not advance the pattern; release next round. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-charge-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        CombatState& combat = state.combat;
        // scout_sniper pattern: Attack 7, HeavyCharge 18, Attack 9.
        combat.enemies = {MakeTestEnemy("scout_sniper")};
        state.player.armor = 0;

        Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded,
                "EndTurn must resolve the enemy turn");
        Require(state.player.hp == 73, "the calibration shot must deal seven damage");

        Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded,
                "EndTurn must resolve the enemy turn");
        Require(combat.enemies[0].isCharging && combat.enemies[0].patternIndex == 1,
                "HeavyCharge must set the charging flag without advancing the pattern");
        Require(state.player.hp == 73, "charging must not deal damage yet");

        Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded,
                "EndTurn must resolve the enemy turn");
        Require(!combat.enemies[0].isCharging && combat.enemies[0].patternIndex == 2,
                "the charged attack must release and advance the pattern");
        Require(state.player.hp == 55, "the charged sniper shot must deal eighteen damage");
    }

    // --- Status ticks: bleed ignores armor and can finish off an enemy. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-bleed-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        CombatState& combat = state.combat;
        // rifleman pattern: Attack 8, Attack 8, Defend 5.
        combat.enemies = {MakeTestEnemy("rifleman")};
        combat.enemies[0].armor = 10;
        combat.enemies[0].statuses = {{StatusType::Bleed, 3, 2}};
        state.player.armor = 0;

        Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded,
                "EndTurn must resolve the enemy turn");
        Require(combat.enemies[0].hp == 35 && combat.enemies[0].armor == 10,
                "bleed must damage HP without touching armor");
        Require(combat.enemies[0].statuses.size() == 1 &&
                    combat.enemies[0].statuses[0].duration == 1,
                "bleed duration must tick down at end of round");

        // Bleeding out finishes the enemy and ends the combat in victory.
        combat.enemies[0].hp = 2;
        Require(engine.EndTurn(state, rng) == CombatActionResult::Victory,
                "a bleeding enemy must be finished off at end of round");
        Require(combat.enemies.size() == 1 && combat.enemies[0].hp <= 0 &&
                    CombatEngine::LivingEnemyCount(combat) == 0,
                "dead enemies must remain listed but count as dead");
        Require(combat.phase == CombatPhase::Victory && CombatEngine::IsOver(combat),
                "victory must set the combat phase");
    }

    // --- Evade: one stack negates a whole attack. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-evade-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        CombatState& combat = state.combat;
        combat.enemies = {MakeTestEnemy("rifleman")};
        state.player.armor = 0;
        combat.playerStatuses = {{StatusType::Evade, 1, 2}};

        Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded,
                "EndTurn must resolve the enemy turn");
        Require(state.player.hp == 80, "evade must negate the attack entirely");
        Require(combat.playerStatuses.empty(), "a spent evade stack must be removed");
    }

    // --- Defeat: lethal damage ends the combat immediately. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-defeat-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        CombatState& combat = state.combat;
        // scout_sniper pattern: Attack 7, HeavyCharge 18, Attack 9.
        combat.enemies = {MakeTestEnemy("scout_sniper")};
        state.player.hp = 5;
        state.player.armor = 0;

        Require(engine.EndTurn(state, rng) == CombatActionResult::Defeat,
                "lethal damage must end the combat in defeat");
        Require(state.player.hp == 0 && combat.phase == CombatPhase::Defeat &&
                    CombatEngine::IsOver(combat),
                "defeat must clamp HP to zero and set the combat phase");
    }

    // --- Summon: reinforcements join up to the four-enemy cap. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-summon-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        CombatState& combat = state.combat;
        state.player.hp = 100000;
        state.player.maxHp = 100000;
        const EnemyDef* gunnerDef = GetEnemyDef("support_gunner");
        Require(gunnerDef != nullptr, "support_gunner def missing");
        // support_gunner pattern: Attack 5, Attack 12, Summon 1.
        combat.enemies = {MakeTestEnemy("support_gunner")};
        combat.enemies[0].patternIndex = 2;
        combat.enemies[0].currentIntent = gunnerDef->pattern[2];

        Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded,
                "EndTurn must resolve the enemy turn");
        Require(combat.enemies.size() == 2 && combat.enemies[1].defId == "rifleman" &&
                    combat.enemies[1].hp == 38,
                "summon must add a fresh rifleman");

        // Fill the battlefield to the cap; further summons are refused.
        combat.enemies.push_back(MakeTestEnemy("rifleman"));
        combat.enemies.push_back(MakeTestEnemy("rifleman"));
        combat.enemies[0].patternIndex = 2;
        combat.enemies[0].currentIntent = gunnerDef->pattern[2];
        Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded,
                "EndTurn must resolve the enemy turn");
        Require(combat.enemies.size() == 4, "summons must respect the four-enemy cap");
    }

    // --- Blinded: skips the intent and interrupts a HeavyCharge. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-blinded-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        CombatState& combat = state.combat;
        // scout_sniper pattern: Attack 7, HeavyCharge 18, Attack 9.
        combat.enemies = {MakeTestEnemy("scout_sniper")};
        state.player.armor = 0;
        combat.enemies[0].statuses = {{StatusType::Blinded, 1, 2}};

        Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded,
                "EndTurn must resolve the enemy turn");
        Require(state.player.hp == 80 && combat.enemies[0].patternIndex == 1,
                "blinded must skip the current intent and advance the pattern");

        Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded,
                "EndTurn must resolve the enemy turn");
        Require(!combat.enemies[0].isCharging && combat.enemies[0].patternIndex == 2,
                "blinded must skip a HeavyCharge intent");
        Require(state.player.hp == 80, "a skipped intent must not deal damage");

        combat.enemies[0].isCharging = true;
        combat.enemies[0].statuses = {{StatusType::Blinded, 1, 1}};
        Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded,
                "EndTurn must resolve the enemy turn");
        Require(!combat.enemies[0].isCharging && state.player.hp == 80,
                "blinded must interrupt an existing charge and skip the action");
        Require(combat.enemies[0].statuses.empty(), "blinded must expire");
    }

    // --- Debuff: Suppressed survives the end-of-round tick. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-debuff-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        CombatState& combat = state.combat;
        // jammer pattern: Debuff 1, Attack 7, Debuff 1.
        combat.enemies = {MakeTestEnemy("jammer")};
        state.player.armor = 0;

        Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded,
                "EndTurn must resolve the enemy turn");
        Require(combat.playerStatuses.size() == 1 &&
                    combat.playerStatuses[0].type == StatusType::Suppressed &&
                    combat.playerStatuses[0].duration == 1,
                "the jammer debuff must survive the end-of-round tick");

        // While Suppressed the player deals reduced damage.
        combat.pile.hand = {{1U, "rifle_burst", false}};
        ResetCombatResources(state);
        Require(engine.PlayCard(state, 0, 0, rng) == CombatActionResult::CardPlayed,
                "card play must succeed");
        Require(combat.enemies[0].hp == 39,
                "Suppressed must reduce rifle_burst against the jammer's armor");

        // The debuff expires after its second round.
        Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded,
                "EndTurn must resolve the enemy turn");
        Require(combat.playerStatuses.empty(), "Suppressed must expire after two rounds");
    }

    // --- Battle log: capped at sixty entries with the newest line last. ---
    {
        GameState state = MakeCombatTestState();
        Rng rng("combat-log-test");
        engine.StartCombat(state, NodeType::Combat, rng);
        CombatState& combat = state.combat;
        state.player.hp = 100000;
        state.player.maxHp = 100000;
        for (int round = 0; round < 40; ++round) {
            Require(engine.EndTurn(state, rng) == CombatActionResult::TurnEnded,
                    "EndTurn must resolve the enemy turn");
        }
        Require(combat.battleLog.size() == 60, "the battle log must cap at sixty entries");
        Require(combat.battleLog.back().find(u8"回合") != std::string::npos,
                "the newest battle log line must come last");
    }
}

std::vector<SelfTestResult> gLastResults;

} // namespace

const std::vector<SelfTestResult>& LastSelfTestResults() {
    return gLastResults;
}

int RunSelfTests() {
    struct Suite {
        const char* name;
        void (*run)();
    };
    static const Suite suites[] = {
        {"Seeded PRNG", TestRng},
        {"Static data and deck engine", TestDataAndDeck},
        {"DAG map (128 seeds, reachability and crossings)", TestDagMap},
        {"Save/settings serialization and corruption guards", TestStorage},
        {"Combat FSM and damage pipeline", TestCombat}
    };

    gLastResults.clear();
    gLastResults.reserve(sizeof(suites) / sizeof(suites[0]));
    int failures = 0;
    for (const Suite& suite : suites) {
        SelfTestResult result;
        result.name = suite.name;
        try {
            suite.run();
            result.passed = true;
            result.detail = "passed";
            std::cout << "[PASS] " << result.name << '\n';
        } catch (const std::exception& exception) {
            result.passed = false;
            result.detail = exception.what();
            std::cerr << "[FAIL] " << result.name << ": " << result.detail << '\n';
            ++failures;
        } catch (...) {
            result.passed = false;
            result.detail = "unknown exception";
            std::cerr << "[FAIL] " << result.name << ": " << result.detail << '\n';
            ++failures;
        }
        gLastResults.push_back(std::move(result));
    }

    std::cout << "[SUMMARY] " << (gLastResults.size() - static_cast<std::size_t>(failures))
              << '/' << gLastResults.size() << " suites passed.\n";
    return failures == 0 ? 0 : 1;
}

} // namespace pz

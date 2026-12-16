#include "ui/App.hpp"

#include "core/Rng.hpp"
#include "core/Storage.hpp"
#include "data/GameData.hpp"
#include "engine/CombatEngine.hpp"
#include "engine/DagMap.hpp"
#include "engine/DeckEngine.hpp"
#include "engine/Sound.hpp"
#include "ui/CombatView.hpp"
#include "ui/MapView.hpp"
#include "ui/Renderer.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <limits>
#include <random>
#include <string>
#include <utility>

namespace pz {
namespace {

void DrawLabel(const std::string& text, Vector2 position, float size, Color tint) {
    DrawTextEx(RendererFont(), text.c_str(), position, size, 1.0f, tint);
}

std::string MakeRandomSeed() {
    static constexpr char alphabet[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    const auto now = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    std::random_device device;
    Rng rng(static_cast<std::uint32_t>(now) ^ static_cast<std::uint32_t>(device()));
    std::string seed;
    seed.reserve(10U);
    for (int index = 0; index < 10; ++index) {
        seed.push_back(alphabet[static_cast<std::size_t>(rng.UniformInt(0, 61))]);
    }
    return seed;
}

bool IsValidSeed(const std::string& seed) {
    return !seed.empty() && std::all_of(seed.begin(), seed.end(), [](unsigned char character) {
        return std::isalnum(character) != 0;
    });
}

} // namespace

bool App::Initialize() {
    InitializeRenderer(24);
    LoadSettings(state_.audio);
    Sound::init(state_.audio);
    RefreshContinueAvailability();
    initialized_ = true;
    return true;
}

void App::Run() {
    if (!initialized_) return;
    while (!WindowShouldClose()) {
        updateFX(GetFrameTime());
        HandleInput();
        BeginDrawing();
        ClearBackground(Theme::Background);
        DrawTacticalBackground();
        Draw();
        EndDrawing();
    }
}

void App::Shutdown() {
    if (!initialized_) return;
    Sound::shutdown();
    ShutdownRenderer();
    initialized_ = false;
}

void App::HandleInput() {
    if (IsKeyPressed(KEY_F1)) state_.showF1Overlay = !state_.showF1Overlay;
    if (IsKeyPressed(KEY_F2)) state_.showF2Console = !state_.showF2Console;

    if (state_.screen != ScreenState::Title || !seedInputFocused_) return;
    if (IsKeyPressed(KEY_BACKSPACE) && !seedInput_.empty()) seedInput_.pop_back();

    int codepoint = GetCharPressed();
    while (codepoint > 0) {
        if (codepoint < 128 && seedInput_.size() < 24U &&
            std::isalnum(static_cast<unsigned char>(codepoint)) != 0) {
            seedInput_.push_back(static_cast<char>(codepoint));
        }
        codepoint = GetCharPressed();
    }
    if (IsKeyPressed(KEY_ENTER) && !seedInput_.empty()) {
        StartNewRun(selectedClass_, seedInput_);
    }
}

void App::Draw() {
    const Vector2 shake = getShakeOffset();
    Camera2D camera{};
    camera.target = shake;
    camera.offset = {0.0f, 0.0f};
    camera.rotation = 0.0f;
    camera.zoom = 1.0f;
    BeginMode2D(camera);
    SetHitboxInputOffset(shake);

    const bool modalWasOpen = modals_.IsOpen();
    if (modalWasOpen) {
        SetHitboxInputEnabled(true);
        DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Fade(Theme::Background, 0.72f));
    } else {
        SetHitboxInputEnabled(!state_.showF1Overlay && !state_.showF2Console);
        switch (state_.screen) {
            case ScreenState::Title:
                DrawMainMenu();
                break;
            case ScreenState::Map:
                DrawMapScreen();
                break;
            case ScreenState::Combat:
                DrawCombatScreen();
                break;
            case ScreenState::Victory:
                DrawHud();
                DrawResultScreen(true);
                break;
            case ScreenState::GameOver:
                DrawHud();
                DrawResultScreen(false);
                break;
        }
    }

    if (modalWasOpen) {
        HandleModalAction(modals_.Draw(state_));
    } else {
        SetHitboxInputEnabled(true);
        DrawDebugOverlays();
    }

    if (!notice_.empty() && GetTime() < noticeUntil_) {
        const float width = static_cast<float>(GetScreenWidth());
        DrawPanel({20.0f, static_cast<float>(GetScreenHeight()) - 46.0f, width - 40.0f, 30.0f});
        DrawLabel(notice_, {32.0f, static_cast<float>(GetScreenHeight()) - 42.0f},
                  16.0f, Theme::Amber);
    }
    drawFX();
    SetHitboxInputEnabled(true);
    SetHitboxInputOffset({0.0f, 0.0f});
    EndMode2D();
}

void App::DrawMainMenu() {
    const float screenWidth = static_cast<float>(GetScreenWidth());
    DrawLabel("PROTOCOL ZERO", {34.0f, 22.0f}, 32.0f, Theme::Green);
    DrawLabel(u8"灰狼特遣隊 // 戰術行動簡報", {36.0f, 62.0f}, 19.0f, Theme::MutedText);

    DrawLabel("SEED", {36.0f, 112.0f}, 16.0f, Theme::Amber);
    const Rectangle seedBounds{96.0f, 101.0f, 300.0f, 42.0f};
    const bool seedHovered = HitboxHovered(seedBounds);
    if (seedHovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Sound::play(SoundEvent::UiClick);
        seedInputFocused_ = true;
    }
    DrawPanel(seedBounds, seedInputFocused_ || seedHovered);
    DrawLabel(seedInput_.empty() ? "TYPE SEED" : seedInput_,
              {seedBounds.x + 12.0f, seedBounds.y + 9.0f}, 19.0f,
              seedInput_.empty() ? Theme::MutedText : Theme::Text);
    if (seedInputFocused_) {
        const float caretX = seedBounds.x + 14.0f +
            MeasureTextEx(RendererFont(), seedInput_.c_str(), 19.0f, 1.0f).x;
        DrawLineEx({caretX, seedBounds.y + 8.0f}, {caretX, seedBounds.y + 33.0f},
                   1.5f, Theme::Green);
    }
    if (DrawButton({408.0f, 101.0f, 132.0f, 42.0f}, u8"隨機生成")) {
        seedInput_ = MakeRandomSeed();
        seedInputFocused_ = false;
    }
    DrawLabel(u8"僅限英文字母與數字", {552.0f, 113.0f}, 14.0f, Theme::MutedText);
    DrawLabel(u8"音效", {screenWidth - 420.0f, 113.0f}, 15.0f, Theme::MutedText);
    if (DrawButton({screenWidth - 366.0f, 101.0f, 104.0f, 42.0f},
                   state_.audio.muted ? u8"靜音中" : u8"音效開啟")) {
        state_.audio.muted = !state_.audio.muted;
        Sound::setSettings(state_.audio);
        const StorageResult saved = SaveSettings(state_.audio);
        if (!saved) SetNotice(std::string("SETTINGS WARNING: ") + saved.message);
    }
    if (DrawButton({screenWidth - 252.0f, 101.0f, 42.0f, 42.0f}, "-")) {
        state_.audio.masterVolume = std::max(0.0f, state_.audio.masterVolume - 0.1f);
        Sound::setSettings(state_.audio);
        const StorageResult saved = SaveSettings(state_.audio);
        if (!saved) SetNotice(std::string("SETTINGS WARNING: ") + saved.message);
    }
    if (DrawButton({screenWidth - 202.0f, 101.0f, 42.0f, 42.0f}, "+")) {
        state_.audio.masterVolume = std::min(1.0f, state_.audio.masterVolume + 0.1f);
        Sound::setSettings(state_.audio);
        const StorageResult saved = SaveSettings(state_.audio);
        if (!saved) SetNotice(std::string("SETTINGS WARNING: ") + saved.message);
    }
    DrawLabel(TextFormat("%d%%", static_cast<int>(state_.audio.masterVolume * 100.0f + 0.5f)),
              {screenWidth - 148.0f, 113.0f}, 15.0f, Theme::Amber);

    const float cardY = 166.0f;
    const float cardHeight = 350.0f;
    const float cardGap = 14.0f;
    const float cardWidth = (screenWidth - 68.0f - cardGap * 2.0f) / 3.0f;
    const auto& classes = GetClassDefs();
    for (std::size_t index = 0; index < classes.size(); ++index) {
        const ClassDef& classDef = classes[index];
        const float x = 34.0f + static_cast<float>(index) * (cardWidth + cardGap);
        const Rectangle cardBounds{x, cardY, cardWidth, cardHeight};
        const bool selected = classDef.id == selectedClass_;
        const bool hovered = HitboxHovered(cardBounds);
        if (hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            Sound::play(SoundEvent::UiClick);
            selectedClass_ = classDef.id;
            seedInputFocused_ = false;
        }
        DrawPanel(cardBounds, selected || hovered);

        DrawLabel(classDef.name, {x + 20.0f, cardY + 18.0f}, 26.0f,
                  selected ? Theme::Green : Theme::Text);
        DrawLabel(classDef.description, {x + 20.0f, cardY + 61.0f}, 16.0f, Theme::MutedText);
        DrawHealthArmorBar({x + 20.0f, cardY + 103.0f, cardWidth - 40.0f, 16.0f},
                           classDef.initialHp, classDef.initialHp,
                           classDef.initialArmor, std::max(1, classDef.initialArmor));
        DrawLabel(TextFormat("HP %d   ARMOR %d", classDef.initialHp, classDef.initialArmor),
                  {x + 20.0f, cardY + 126.0f}, 16.0f, Theme::Text);

        const WeaponDef* weapon = GetWeaponDef(classDef.initialWeaponId);
        DrawLabel(u8"起始裝備", {x + 20.0f, cardY + 163.0f}, 16.0f, Theme::Amber);
        DrawLabel(weapon != nullptr ? weapon->name : classDef.initialWeaponId,
                  {x + 20.0f, cardY + 188.0f}, 18.0f, Theme::Text);
        if (weapon != nullptr) {
            DrawLabel(TextFormat("MAGAZINE  %d  |  BONUS DMG  +%d", weapon->maxAmmo, weapon->bonusDamage),
                      {x + 20.0f, cardY + 216.0f}, 14.0f, Theme::MutedText);
        }
        DrawLabel(u8"起始牌組 10 張", {x + 20.0f, cardY + 250.0f}, 16.0f, Theme::Cyan);
        for (std::size_t cardIndex = 0; cardIndex < 3U && cardIndex < classDef.starterCardIds.size(); ++cardIndex) {
            const CardDef* card = GetCardDef(classDef.starterCardIds[cardIndex]);
            const std::string cardName = card != nullptr ? card->name : classDef.starterCardIds[cardIndex];
            DrawLabel(std::string("- ") + cardName,
                      {x + 24.0f, cardY + 278.0f + static_cast<float>(cardIndex) * 21.0f},
                      14.0f, Theme::MutedText);
        }
    }

    if (DrawButton({screenWidth * 0.5f - 136.0f, 548.0f, 272.0f, 52.0f}, u8"開始行動")) {
        if (!IsValidSeed(seedInput_)) {
            SetNotice(u8"Seed 必須至少包含一個英文字母或數字。");
        } else {
            StartNewRun(selectedClass_, seedInput_);
        }
    }
    if (DrawButton({screenWidth - 246.0f, 548.0f, 212.0f, 52.0f}, u8"繼續行動", hasContinueSave_)) {
        ContinueRun();
    }
    DrawLabel(hasContinueSave_ ? u8"找到有效的本機存檔。" : u8"尚無有效 save.dat。",
              {screenWidth - 246.0f, 608.0f}, 14.0f,
              hasContinueSave_ ? Theme::Green : Theme::MutedText);
    DrawLabel("F1 MONITOR  |  F2 DEBUG CONSOLE", {34.0f, 626.0f}, 14.0f, Theme::MutedText);
}

void App::DrawHud() {
    const float width = static_cast<float>(GetScreenWidth());
    DrawRectangle(0, 0, static_cast<int>(width), 84, Theme::Panel);
    DrawLineEx({0.0f, 83.0f}, {width, 83.0f}, 1.5f, Theme::Border);

    DrawLabel(state_.player.callsign, {18.0f, 8.0f}, 16.0f, Theme::Green);
    DrawHealthArmorBar({18.0f, 37.0f, 142.0f, 24.0f}, state_.player.hp, state_.player.maxHp,
                       state_.player.armor, state_.player.maxArmor);
    DrawLabel(TextFormat("HP %d/%d  ARM %d/%d", state_.player.hp, state_.player.maxHp,
                         state_.player.armor, state_.player.maxArmor),
              {170.0f, 39.0f}, 14.0f, Theme::Text);
    DrawLabel(TextFormat("AMMO %d/%d", state_.player.ammo, state_.player.maxAmmo),
              {366.0f, 39.0f}, 15.0f, Theme::Cyan);
    DrawLabel(TextFormat("$ %d", state_.player.money), {473.0f, 39.0f}, 16.0f, Theme::Amber);
    DrawLabel(TextFormat("LV %d  EXP %d/%d", state_.player.level, state_.player.exp,
                         state_.player.nextExp), {552.0f, 39.0f}, 14.0f, Theme::Text);

    const float saveX = width - 222.0f;
    const float equipmentX = saveX - 100.0f;
    const float deckX = equipmentX - 114.0f;
    if (DrawButton({deckX, 20.0f, 106.0f, 44.0f}, u8"牌組檢視")) {
        modals_.OpenDeck();
    }
    if (DrawButton({equipmentX, 20.0f, 92.0f, 44.0f}, u8"裝備欄")) {
        modals_.OpenEquipment();
    }
    if (DrawButton({saveX, 20.0f, 204.0f, 44.0f}, u8"儲存並回主畫面")) {
        SaveAndReturnToMenu();
    }
}

void App::DrawMapScreen() {
    DrawHud();
    const int selectedNodeId = DrawMapView(state_.map);
    if (!modals_.IsOpen() && selectedNodeId >= 0) {
        MapNode* current = FindMapNode(state_.map, state_.map.currentNodeId);
        MapNode* selected = FindMapNode(state_.map, selectedNodeId);
        const bool linked = current != nullptr && current->cleared &&
            std::find(current->nextNodeIds.begin(), current->nextNodeIds.end(), selectedNodeId) !=
                current->nextNodeIds.end();
        if (linked && selected != nullptr && !selected->visited) {
            selected->visited = true;
            state_.map.currentNodeId = selectedNodeId;
            pendingNodeId_ = selectedNodeId;
            const StorageResult saved = SaveGame(state_);
            if (!saved) SetNotice(std::string("SAVE WARNING: ") + saved.message);
            OpenCurrentNode();
        }
    }

    const MapNode* current = FindMapNode(state_.map, state_.map.currentNodeId);
    if (current != nullptr && !current->cleared && !modals_.IsOpen()) {
        if (DrawButton({static_cast<float>(GetScreenWidth()) - 238.0f, 103.0f, 204.0f, 42.0f},
                       u8"繼續目前節點")) {
            OpenCurrentNode();
        }
    }
}

void App::DrawCombatScreen() {
    DrawHud();
    const CombatViewResult result = combatView_.Draw(state_, combatEngine_, combatRng_);
    if (result == CombatViewResult::Victory) {
        HandleCombatVictory();
    } else if (result == CombatViewResult::Defeat) {
        HandleCombatDefeat();
    }
}

void App::DrawResultScreen(bool victory) {
    const float width = static_cast<float>(GetScreenWidth());
    const float height = static_cast<float>(GetScreenHeight());
    DrawRectangle(0, 84, static_cast<int>(width), static_cast<int>(height - 84.0f),
                  Fade(Theme::Background, 215.0f / 255.0f));
    const Rectangle panel{width * 0.5f - 300.0f, height * 0.5f - 145.0f, 600.0f, 290.0f};
    DrawPanel(panel, true);
    DrawLabel(victory ? "MISSION COMPLETE" : "MISSION TERMINATED",
              {panel.x + 34.0f, panel.y + 38.0f}, 28.0f,
              victory ? Theme::Green : Theme::Red);
    DrawLabel(victory ? u8"黑鷹指揮官已被擊潰，行動成功。" : u8"本次行動已結束。",
              {panel.x + 34.0f, panel.y + 100.0f}, 20.0f, Theme::Text);
    DrawLabel(TextFormat("NODES CLEARED  %d  |  KILLS  %d", state_.stats.nodesCleared, state_.stats.kills),
              {panel.x + 34.0f, panel.y + 145.0f}, 16.0f, Theme::MutedText);
    if (DrawButton({panel.x + 34.0f, panel.y + 205.0f, 215.0f, 48.0f},
                   debugBossTestActive_ ? u8"恢復測試前進度" : u8"返回主畫面")) {
        if (debugBossTestActive_) RestoreDebugBossTest();
        else SaveAndReturnToMenu();
    }
    if (DrawButton({panel.x + 275.0f, panel.y + 205.0f, 285.0f, 48.0f},
                   debugBossTestActive_ ? u8"結束 Boss 測試" : u8"結束測試並回主畫面")) {
        if (debugBossTestActive_) RestoreDebugBossTest();
        else {
            EndRun();
            state_.screen = ScreenState::Title;
            RefreshContinueAvailability();
        }
    }
}

void App::DrawDebugOverlays() {
    if (state_.showF1Overlay) devTools_.DrawF1(state_);
    if (state_.showF2Console) {
        const DevToolAction action = devTools_.DrawF2(state_, combatRng_);
        if (action == DevToolAction::StartBossTest) StartBossTest();
    }
}

void App::StartBossTest() {
    if (state_.screen != ScreenState::Map || state_.map.nodes.empty()) {
        SetNotice(u8"Boss 測試僅能從有效地圖啟動。", 3.0);
        return;
    }
    const auto boss = std::find_if(state_.map.nodes.begin(), state_.map.nodes.end(),
        [](const MapNode& node) { return node.type == NodeType::Boss; });
    if (boss == state_.map.nodes.end()) {
        SetNotice(u8"目前地圖找不到 Boss 節點。", 3.0);
        return;
    }

    debugBossStateSnapshot_ = state_;
    debugBossEngineSnapshot_ = combatEngine_;
    debugBossTestActive_ = true;
    state_.map.currentNodeId = boss->id;
    if (MapNode* currentBoss = FindMapNode(state_.map, boss->id)) {
        currentBoss->visited = true;
        currentBoss->cleared = false;
    }
    Rng debugRng(state_.seed + "-debug-boss");
    combatEngine_.StartCombat(state_, NodeType::Boss, debugRng);
    state_.screen = ScreenState::Combat;
    SetNotice(u8"Boss 測試戰開始；退出後會恢復原進度，不會寫入存檔。", 4.0);
}

void App::RestoreDebugBossTest() {
    if (!debugBossTestActive_) return;
    state_ = std::move(debugBossStateSnapshot_);
    combatEngine_ = debugBossEngineSnapshot_;
    combatView_ = CombatView{};
    pendingNodeId_ = -1;
    debugBossTestActive_ = false;
    SetNotice(u8"Boss 測試結束，已恢復測試前進度。", 3.0);
}

void App::StartNewRun(ClassId classId, const std::string& seed) {
    if (!IsValidSeed(seed)) {
        SetNotice(u8"Seed 格式無效，請只輸入英文字母或數字。");
        return;
    }
    const ClassDef* classDef = GetClassDef(classId);
    if (classDef == nullptr) {
        SetNotice("ERROR: selected class is unavailable.");
        return;
    }

    try {
        GameState fresh;
        fresh.audio = state_.audio;
        fresh.seed = seed;
        fresh.screen = ScreenState::Map;
        fresh.map = GenerateDagMap(seed);
        fresh.player = PlayerState{};
        fresh.player.classId = classId;
        fresh.player.hp = classDef->initialHp;
        fresh.player.maxHp = classDef->initialHp;
        fresh.player.weaponId = classDef->initialWeaponId;
        if (!fresh.player.weaponId.empty()) fresh.player.ownedWeaponIds.push_back(fresh.player.weaponId);

        const WeaponDef* weapon = GetWeaponDef(classDef->initialWeaponId);
        fresh.player.maxAmmo = weapon != nullptr ? weapon->maxAmmo : 6;
        fresh.player.ammo = fresh.player.maxAmmo;

        const ArmorDef* armor = nullptr;
        const auto& armorDefs = GetArmorDefs();
        if (!armorDefs.empty()) armor = &armorDefs[1U < armorDefs.size() ? 1U : 0U];
        if (armor != nullptr) {
            fresh.player.armorId = armor->id;
            fresh.player.ownedArmorIds.push_back(armor->id);
            fresh.player.maxArmor = armor->maxArmor;
            fresh.player.armor = std::min(classDef->initialArmor, armor->maxArmor);
        } else {
            fresh.player.maxArmor = std::max(classDef->initialArmor, 1);
            fresh.player.armor = classDef->initialArmor;
        }

        fresh.player.masterDeck = CreateStarterDeck(classId);
        Rng rng(seed);
        InitializeDeck(fresh.combat.pile, fresh.player.masterDeck, rng);
        DrawCards(fresh.combat.pile, 5U, rng);

        state_ = std::move(fresh);
        combatEngine_ = CombatEngine{};
        combatView_ = CombatView{};
        combatRng_ = Rng(seed + "-combat");
        pendingNodeId_ = -1;
        seedInputFocused_ = false;
        seedInput_ = seed;
        const StorageResult saved = SaveGame(state_);
        if (saved) {
            hasContinueSave_ = true;
            SetNotice(u8"新行動已建立並儲存。", 3.0);
        } else {
            SetNotice(std::string("RUN STARTED; SAVE WARNING: ") + saved.message, 5.0);
        }
    } catch (const std::exception& exception) {
        SetNotice(std::string("RUN INITIALIZATION FAILED: ") + exception.what(), 5.0);
    }
}

bool App::ContinueRun() {
    GameState loaded;
    const StorageResult result = LoadGame(loaded);
    if (!result || loaded.map.nodes.empty() || FindMapNode(loaded.map, loaded.map.currentNodeId) == nullptr) {
        hasContinueSave_ = false;
        SetNotice(std::string("LOAD FAILED: ") + result.message, 5.0);
        return false;
    }
    loaded.audio = state_.audio;
    const MapNode* loadedNode = FindMapNode(loaded.map, loaded.map.currentNodeId);
    if (loaded.player.hp <= 0) loaded.screen = ScreenState::GameOver;
    else if (loadedNode != nullptr && loadedNode->type == NodeType::Boss && loadedNode->cleared) {
        loaded.screen = ScreenState::Victory;
    } else loaded.screen = ScreenState::Map;
    loaded.showF1Overlay = false;
    loaded.showF2Console = false;
    state_ = std::move(loaded);
    combatEngine_ = CombatEngine{};
    combatView_ = CombatView{};
    combatRng_ = Rng(state_.seed + "-combat");
    seedInput_ = state_.seed;
    pendingNodeId_ = -1;
    seedInputFocused_ = false;
    hasContinueSave_ = true;
    if (state_.screen == ScreenState::Map && state_.player.nextExp > 0 &&
        state_.player.exp >= state_.player.nextExp) {
        OpenPendingLevelUp();
    }
    SetNotice(u8"行動進度已載入。", 3.0);
    return true;
}

void App::RefreshContinueAvailability() {
    std::error_code error;
    if (!std::filesystem::exists("save.dat", error) || error) {
        hasContinueSave_ = false;
        return;
    }
    GameState candidate;
    const StorageResult result = LoadGame(candidate);
    hasContinueSave_ = result && !candidate.map.nodes.empty() &&
        FindMapNode(candidate.map, candidate.map.currentNodeId) != nullptr &&
        GetClassDef(candidate.player.classId) != nullptr;
}

void App::OpenCurrentNode() {
    const MapNode* node = FindMapNode(state_.map, state_.map.currentNodeId);
    if (node == nullptr) {
        SetNotice("ERROR: current map node is missing.");
        return;
    }
    pendingNodeId_ = node->id;
    if (node->type == NodeType::Combat || node->type == NodeType::Elite || node->type == NodeType::Boss) {
        combatEngine_.StartCombat(state_, node->type, combatRng_);
        Sound::play(SoundEvent::CardDraw);
        state_.screen = ScreenState::Combat;
    } else {
        state_.screen = ScreenState::Map;
        switch (node->type) {
            case NodeType::Event: modals_.OpenEvent(state_); break;
            case NodeType::Shop: modals_.OpenShop(state_); break;
            case NodeType::Safehouse: modals_.OpenSafehouse(); break;
            case NodeType::Combat:
            case NodeType::Elite:
            case NodeType::Boss:
                break;
        }
    }
}

void App::CompleteCurrentNode() {
    MapNode* node = FindMapNode(state_.map, state_.map.currentNodeId);
    if (node == nullptr) {
        SetNotice("ERROR: current map node is missing.");
        return;
    }
    const bool isBoss = node->type == NodeType::Boss;
    if (!node->cleared) {
        node->cleared = true;
        ++state_.stats.nodesCleared;
    }
    pendingNodeId_ = -1;
    state_.screen = isBoss ? ScreenState::Victory : ScreenState::Map;
    const StorageResult saved = SaveGame(state_);
    if (!saved) SetNotice(std::string("SAVE WARNING: ") + saved.message, 5.0);
    else if (!isBoss) SetNotice(u8"節點完成，路線進度已儲存。", 3.0);
}

void App::HandleCombatVictory() {
    Sound::play(SoundEvent::Victory);
    if (debugBossTestActive_) {
        state_.screen = ScreenState::Victory;
        pendingNodeId_ = -1;
        SetNotice(u8"Boss 測試戰勝利；選擇恢復即可保留原本存檔。", 4.0);
        return;
    }
    const MapNode* node = FindMapNode(state_.map, state_.map.currentNodeId);
    const NodeType type = node != nullptr ? node->type : NodeType::Combat;

    // Rewards rise with route depth so later shops remain viable after stronger fights.
    const int depth = node != nullptr ? std::clamp(node->layer - 1, 0, 7) : 0;
    int expReward = 25 + depth * 5;
    int moneyReward = 25 + depth * 4;
    if (type == NodeType::Elite) {
        expReward = 50 + depth * 8;
        moneyReward = 50 + depth * 8;
    } else if (type == NodeType::Boss) {
        expReward = 125;
        moneyReward = 100;
    }
    const long long awarded = std::max(0LL, static_cast<long long>(expReward));
    state_.player.exp = static_cast<int>(std::min<long long>(std::numeric_limits<int>::max(),
        static_cast<long long>(state_.player.exp) + awarded));
    state_.player.money = state_.player.money <= std::numeric_limits<int>::max() - moneyReward
        ? state_.player.money + moneyReward : std::numeric_limits<int>::max();

    if (type == NodeType::Elite) combatEngine_.GrantEliteWinDrawBonus(state_);

    CompleteCurrentNode();
    // The boss ends the run on the victory screen, so no reward modal there.
    if (type != NodeType::Boss) modals_.OpenReward(state_);
    SetNotice(u8"戰鬥勝利：已發放經驗與補給。", 3.0);
}

void App::HandleCombatDefeat() {
    state_.screen = ScreenState::GameOver;
    if (debugBossTestActive_) {
        pendingNodeId_ = -1;
        SetNotice(u8"Boss 測試戰失敗；選擇恢復即可保留原本存檔。", 4.0);
        return;
    }
    pendingNodeId_ = -1;
    SaveGame(state_);
    SetNotice(u8"行動人員陣亡，任務已終止。", 5.0);
}

bool App::OpenPendingLevelUp() {
    if (state_.player.nextExp <= 0 || state_.player.exp < state_.player.nextExp) return false;
    state_.player.exp -= state_.player.nextExp;
    if (state_.player.level < std::numeric_limits<int>::max()) ++state_.player.level;
    const long long nextThreshold = static_cast<long long>(state_.player.nextExp) +
        std::max(1, state_.player.nextExp / 2);
    state_.player.nextExp = static_cast<int>(std::min<long long>(nextThreshold,
        std::numeric_limits<int>::max()));
    modals_.OpenLevelUp(state_);
    // Persist after the player selects a perk. A crash while the choice is open
    // must not consume the level-up without granting its reward.
    return true;
}

void App::HandleModalAction(ModalAction action) {
    switch (action) {
        case ModalAction::None:
            break;
        case ModalAction::StateChanged: {
            const StorageResult saved = SaveGame(state_);
            if (!saved) SetNotice(std::string("SAVE WARNING: ") + saved.message, 5.0);
            break;
        }
        case ModalAction::CompleteNode:
            CompleteCurrentNode();
            OpenPendingLevelUp();
            break;
        case ModalAction::PlayerDied:
            state_.screen = ScreenState::GameOver;
            pendingNodeId_ = -1;
            SaveGame(state_);
            SetNotice(u8"行動人員陣亡，任務已終止。", 5.0);
            break;
        case ModalAction::RewardResolved:
            if (!OpenPendingLevelUp()) {
                const StorageResult saved = SaveGame(state_);
                if (!saved) SetNotice(std::string("SAVE WARNING: ") + saved.message, 5.0);
            }
            break;
        case ModalAction::LevelUpResolved:
            if (!OpenPendingLevelUp()) {
                const StorageResult saved = SaveGame(state_);
                if (!saved) SetNotice(std::string("SAVE WARNING: ") + saved.message, 5.0);
            }
            break;
    }
}

void App::EndRun() {
    pendingNodeId_ = -1;
    state_.screen = ScreenState::GameOver;
}

void App::SaveAndReturnToMenu() {
    const StorageResult saved = SaveGame(state_);
    if (!saved) {
        SetNotice(std::string("SAVE FAILED: ") + saved.message, 5.0);
        return;
    }
    state_.screen = ScreenState::Title;
    pendingNodeId_ = -1;
    seedInput_ = state_.seed;
    RefreshContinueAvailability();
    SetNotice(u8"進度已儲存，返回主畫面。", 3.0);
}

void App::SetNotice(const std::string& message, double duration) {
    notice_ = message;
    noticeUntil_ = GetTime() + duration;
}

} // namespace pz

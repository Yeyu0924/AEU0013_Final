#include "ui/App.hpp"

#include "core/Rng.hpp"
#include "core/Storage.hpp"
#include "data/GameData.hpp"
#include "engine/DagMap.hpp"
#include "engine/DeckEngine.hpp"
#include "ui/MapView.hpp"
#include "ui/Renderer.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <random>
#include <string>
#include <utility>

namespace pz {
namespace {

void DrawLabel(const std::string& text, Vector2 position, float size, Color tint) {
    DrawTextEx(RendererFont(), text.c_str(), position, size, 1.0f, tint);
}

std::string NodeTypeName(NodeType type) {
    switch (type) {
        case NodeType::Combat: return u8"戰鬥節點";
        case NodeType::Elite: return u8"菁英交戰";
        case NodeType::Event: return u8"戰地事件";
        case NodeType::Shop: return u8"黑市軍火商";
        case NodeType::Safehouse: return u8"安全屋";
        case NodeType::Boss: return "BOSS ENCOUNTER";
    }
    return "UNKNOWN NODE";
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
    RefreshContinueAvailability();
    initialized_ = true;
    return true;
}

void App::Run() {
    if (!initialized_) return;
    while (!WindowShouldClose()) {
        HandleInput();
        BeginDrawing();
        ClearBackground(Theme::Background);
        Draw();
        EndDrawing();
    }
}

void App::Shutdown() {
    if (!initialized_) return;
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
    switch (state_.screen) {
        case ScreenState::Title:
            DrawMainMenu();
            break;
        case ScreenState::Map:
            DrawMapScreen();
            break;
        case ScreenState::Combat:
            DrawCombatPlaceholder();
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

    if (deckOverlay_ || equipmentOverlay_) DrawQuickViewOverlay();
    DrawDebugOverlays();

    if (!notice_.empty() && GetTime() < noticeUntil_) {
        const float width = static_cast<float>(GetScreenWidth());
        DrawPanel({20.0f, static_cast<float>(GetScreenHeight()) - 46.0f, width - 40.0f, 30.0f});
        DrawLabel(notice_, {32.0f, static_cast<float>(GetScreenHeight()) - 42.0f},
                  16.0f, Theme::Amber);
    }
}

void App::DrawMainMenu() {
    const float screenWidth = static_cast<float>(GetScreenWidth());
    DrawLabel("PROTOCOL ZERO", {34.0f, 22.0f}, 32.0f, Theme::Green);
    DrawLabel(u8"灰狼特遣隊 // 戰術行動簡報", {36.0f, 62.0f}, 19.0f, Theme::MutedText);

    DrawLabel("SEED", {36.0f, 112.0f}, 16.0f, Theme::Amber);
    const Rectangle seedBounds{96.0f, 101.0f, 300.0f, 42.0f};
    const bool seedHovered = HitboxHovered(seedBounds);
    if (seedHovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) seedInputFocused_ = true;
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
        deckOverlay_ = true;
        equipmentOverlay_ = false;
    }
    if (DrawButton({equipmentX, 20.0f, 92.0f, 44.0f}, u8"裝備欄")) {
        equipmentOverlay_ = true;
        deckOverlay_ = false;
    }
    if (DrawButton({saveX, 20.0f, 204.0f, 44.0f}, u8"儲存並回主畫面")) {
        SaveAndReturnToMenu();
    }
}

void App::DrawMapScreen() {
    DrawHud();
    const int selectedNodeId = DrawMapView(state_.map);
    if (!nodeOverlay_ && selectedNodeId >= 0) {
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
    if (current != nullptr && !current->cleared && !nodeOverlay_) {
        if (DrawButton({static_cast<float>(GetScreenWidth()) - 238.0f, 103.0f, 204.0f, 42.0f},
                       u8"繼續目前節點")) {
            OpenCurrentNode();
        }
    }
    if (nodeOverlay_) DrawNodePlaceholder();
}

void App::DrawCombatPlaceholder() {
    DrawHud();
    const float width = static_cast<float>(GetScreenWidth());
    const float height = static_cast<float>(GetScreenHeight());
    DrawRectangle(0, 84, static_cast<int>(width), static_cast<int>(height - 84.0f),
                  Fade(Theme::Background, 205.0f / 255.0f));
    const Rectangle panel{width * 0.5f - 330.0f, height * 0.5f - 175.0f, 660.0f, 350.0f};
    DrawPanel(panel, true);
    const MapNode* node = FindMapNode(state_.map, state_.map.currentNodeId);
    const NodeType type = node != nullptr ? node->type : NodeType::Combat;
    DrawLabel("COMBAT VIEW // PHASE 3 PLACEHOLDER",
              {panel.x + 30.0f, panel.y + 28.0f}, 22.0f, Theme::Amber);
    DrawLabel(NodeTypeName(type), {panel.x + 30.0f, panel.y + 77.0f}, 24.0f, Theme::Text);
    DrawLabel(u8"戰鬥介面由 CombatView 模組負責；目前為安全測試佔位畫面。",
              {panel.x + 30.0f, panel.y + 127.0f}, 17.0f, Theme::MutedText);
    DrawLabel(u8"可完成測試遭遇、返回地圖稍後續行，或結束本次測試。",
              {panel.x + 30.0f, panel.y + 159.0f}, 17.0f, Theme::MutedText);
    if (DrawButton({panel.x + 30.0f, panel.y + 232.0f, 190.0f, 54.0f}, u8"完成測試戰鬥")) {
        CompleteCurrentNode();
    }
    if (DrawButton({panel.x + 235.0f, panel.y + 232.0f, 170.0f, 54.0f}, u8"返回地圖")) {
        state_.screen = ScreenState::Map;
        SetNotice(u8"目前節點尚未完成；可從地圖繼續此遭遇。", 4.0);
    }
    if (DrawButton({panel.x + 420.0f, panel.y + 232.0f, 190.0f, 54.0f}, u8"結束測試")) {
        EndRun();
    }
}

void App::DrawNodePlaceholder() {
    const float width = static_cast<float>(GetScreenWidth());
    const float height = static_cast<float>(GetScreenHeight());
    DrawRectangle(0, 84, static_cast<int>(width), static_cast<int>(height - 84.0f),
                  Fade(Theme::Background, 210.0f / 255.0f));
    const Rectangle panel{width * 0.5f - 320.0f, height * 0.5f - 160.0f, 640.0f, 320.0f};
    DrawPanel(panel, true);
    const MapNode* node = FindMapNode(state_.map, state_.map.currentNodeId);
    const NodeType type = node != nullptr ? node->type : NodeType::Event;
    DrawLabel("NODE INTERACTION // PHASE 2 PLACEHOLDER",
              {panel.x + 28.0f, panel.y + 26.0f}, 20.0f, Theme::Cyan);
    DrawLabel(NodeTypeName(type), {panel.x + 28.0f, panel.y + 75.0f}, 26.0f, Theme::Text);
    DrawLabel(u8"此互動模組由 Modals 分支負責；已安全記錄目前路線位置。",
              {panel.x + 28.0f, panel.y + 127.0f}, 16.0f, Theme::MutedText);
    DrawLabel(u8"繼續測試會完成此節點並解鎖下一段路線。",
              {panel.x + 28.0f, panel.y + 158.0f}, 16.0f, Theme::MutedText);
    if (DrawButton({panel.x + 30.0f, panel.y + 220.0f, 190.0f, 52.0f}, u8"完成並返回地圖")) {
        CompleteCurrentNode();
    }
    if (DrawButton({panel.x + 242.0f, panel.y + 220.0f, 164.0f, 52.0f}, u8"稍後處理")) {
        nodeOverlay_ = false;
        SetNotice(u8"節點尚未完成；可從地圖繼續目前節點。", 4.0);
    }
    if (DrawButton({panel.x + 428.0f, panel.y + 220.0f, 180.0f, 52.0f}, u8"結束測試")) {
        EndRun();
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
    if (DrawButton({panel.x + 34.0f, panel.y + 205.0f, 215.0f, 48.0f}, u8"返回主畫面")) {
        SaveAndReturnToMenu();
    }
    if (DrawButton({panel.x + 275.0f, panel.y + 205.0f, 285.0f, 48.0f}, u8"結束測試並回主畫面")) {
        EndRun();
        state_.screen = ScreenState::Title;
        RefreshContinueAvailability();
    }
}

void App::DrawQuickViewOverlay() {
    const float width = static_cast<float>(GetScreenWidth());
    const float height = static_cast<float>(GetScreenHeight());
    DrawRectangle(0, 0, static_cast<int>(width), static_cast<int>(height),
                  Fade(Theme::Background, 220.0f / 255.0f));
    const Rectangle panel{width * 0.5f - 350.0f, height * 0.5f - 245.0f, 700.0f, 490.0f};
    DrawPanel(panel, true);

    if (deckOverlay_) {
        DrawLabel(u8"牌組檢視 // MASTER DECK", {panel.x + 28.0f, panel.y + 24.0f},
                  24.0f, Theme::Cyan);
        DrawLabel(TextFormat("TOTAL CARDS  %d", static_cast<int>(state_.player.masterDeck.size())),
                  {panel.x + 30.0f, panel.y + 68.0f}, 16.0f, Theme::MutedText);
        const std::size_t visibleCount = std::min<std::size_t>(state_.player.masterDeck.size(), 12U);
        for (std::size_t index = 0; index < visibleCount; ++index) {
            const CardInstance& instance = state_.player.masterDeck[index];
            const CardDef* definition = GetCardDef(instance.cardId);
            const std::string name = definition != nullptr ? definition->name : instance.cardId;
            const std::string line = TextFormat("%02d  %s%s", static_cast<int>(index + 1U), name.c_str(),
                                                instance.upgraded ? " +" : "");
            DrawLabel(line, {panel.x + 34.0f, panel.y + 108.0f + static_cast<float>(index) * 26.0f},
                      17.0f, Theme::Text);
        }
    } else {
        DrawLabel(u8"裝備欄 // LOADOUT", {panel.x + 28.0f, panel.y + 24.0f},
                  24.0f, Theme::Cyan);
        const WeaponDef* weapon = GetWeaponDef(state_.player.weaponId);
        const ArmorDef* armor = GetArmorDef(state_.player.armorId);
        DrawLabel(std::string(u8"武器：") + (weapon != nullptr ? weapon->name : state_.player.weaponId),
                  {panel.x + 34.0f, panel.y + 102.0f}, 19.0f, Theme::Text);
        DrawLabel(std::string(u8"護甲：") + (armor != nullptr ? armor->name : state_.player.armorId),
                  {panel.x + 34.0f, panel.y + 148.0f}, 19.0f, Theme::Text);
        DrawLabel(TextFormat("AMMO CAPACITY  %d  |  ARMOR  %d/%d", state_.player.maxAmmo,
                             state_.player.armor, state_.player.maxArmor),
                  {panel.x + 34.0f, panel.y + 195.0f}, 16.0f, Theme::MutedText);
        DrawLabel(u8"配件", {panel.x + 34.0f, panel.y + 250.0f}, 18.0f, Theme::Amber);
        if (state_.player.accessoryIds.empty()) {
            DrawLabel(u8"尚未裝備配件。", {panel.x + 34.0f, panel.y + 282.0f}, 16.0f, Theme::MutedText);
        } else {
            for (std::size_t index = 0; index < state_.player.accessoryIds.size(); ++index) {
                const AccessoryDef* accessory = GetAccessoryDef(state_.player.accessoryIds[index]);
                const std::string name = accessory != nullptr ? accessory->name : state_.player.accessoryIds[index];
                DrawLabel(std::string("- ") + name,
                          {panel.x + 34.0f, panel.y + 282.0f + static_cast<float>(index) * 25.0f},
                          16.0f, Theme::Text);
            }
        }
    }

    if (DrawButton({panel.x + panel.width - 144.0f, panel.y + panel.height - 62.0f,
                    112.0f, 42.0f}, u8"返回")) {
        deckOverlay_ = false;
        equipmentOverlay_ = false;
    }
}

void App::DrawDebugOverlays() {
    const float width = static_cast<float>(GetScreenWidth());
    const float height = static_cast<float>(GetScreenHeight());
    if (state_.showF1Overlay) {
        const Rectangle panel{18.0f, height - 122.0f, 300.0f, 72.0f};
        DrawPanel(panel, true);
        DrawLabel("F1 MONITOR", {panel.x + 12.0f, panel.y + 8.0f}, 15.0f, Theme::Green);
        DrawLabel(TextFormat("LAYERS %d  NODES %d  CLEARED %d", state_.map.layerCount,
                             static_cast<int>(state_.map.nodes.size()), state_.stats.nodesCleared),
                  {panel.x + 12.0f, panel.y + 37.0f}, 13.0f, Theme::Text);
    }
    if (state_.showF2Console) {
        const Rectangle panel{width - 318.0f, height - 122.0f, 300.0f, 72.0f};
        DrawPanel(panel, true);
        DrawLabel("F2 DEBUG CONSOLE", {panel.x + 12.0f, panel.y + 8.0f}, 15.0f, Theme::Amber);
        DrawLabel(TextFormat("SEED %s  |  NODE %d", state_.seed.c_str(), state_.map.currentNodeId),
                  {panel.x + 12.0f, panel.y + 37.0f}, 13.0f, Theme::Text);
    }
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
        fresh.seed = seed;
        fresh.screen = ScreenState::Map;
        fresh.map = GenerateDagMap(seed);
        fresh.player = PlayerState{};
        fresh.player.classId = classId;
        fresh.player.hp = classDef->initialHp;
        fresh.player.maxHp = classDef->initialHp;
        fresh.player.weaponId = classDef->initialWeaponId;

        const WeaponDef* weapon = GetWeaponDef(classDef->initialWeaponId);
        fresh.player.maxAmmo = weapon != nullptr ? weapon->maxAmmo : 6;
        fresh.player.ammo = fresh.player.maxAmmo;

        const ArmorDef* armor = nullptr;
        const auto& armorDefs = GetArmorDefs();
        if (!armorDefs.empty()) armor = &armorDefs[1U < armorDefs.size() ? 1U : 0U];
        if (armor != nullptr) {
            fresh.player.armorId = armor->id;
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
        pendingNodeId_ = -1;
        nodeOverlay_ = false;
        deckOverlay_ = false;
        equipmentOverlay_ = false;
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
    loaded.screen = ScreenState::Map;
    loaded.showF1Overlay = false;
    loaded.showF2Console = false;
    state_ = std::move(loaded);
    seedInput_ = state_.seed;
    pendingNodeId_ = -1;
    nodeOverlay_ = false;
    deckOverlay_ = false;
    equipmentOverlay_ = false;
    seedInputFocused_ = false;
    hasContinueSave_ = true;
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
        nodeOverlay_ = false;
        state_.screen = ScreenState::Combat;
    } else {
        nodeOverlay_ = true;
        state_.screen = ScreenState::Map;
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
    nodeOverlay_ = false;
    pendingNodeId_ = -1;
    state_.screen = isBoss ? ScreenState::Victory : ScreenState::Map;
    const StorageResult saved = SaveGame(state_);
    if (!saved) SetNotice(std::string("SAVE WARNING: ") + saved.message, 5.0);
    else if (!isBoss) SetNotice(u8"節點完成，路線進度已儲存。", 3.0);
}

void App::EndRun() {
    nodeOverlay_ = false;
    deckOverlay_ = false;
    equipmentOverlay_ = false;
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
    nodeOverlay_ = false;
    deckOverlay_ = false;
    equipmentOverlay_ = false;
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

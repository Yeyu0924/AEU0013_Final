#include "ui/DevTools.hpp"

#include "data/GameData.hpp"
#include "engine/CombatEngine.hpp"
#include "engine/DeckEngine.hpp"
#include "engine/DagMap.hpp"
#include "engine/SelfTest.hpp"
#include "ui/Renderer.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

namespace pz {
namespace {

void Label(const std::string& text, Vector2 position, float size, Color tint) {
    DrawTextEx(RendererFont(), text.c_str(), position, size, 1.0f, tint);
}

const char* CombatPhaseName(CombatPhase phase) {
    switch (phase) {
        case CombatPhase::PlayerTurn: return "PLAYER TURN";
        case CombatPhase::EnemyTurn: return "ENEMY TURN";
        case CombatPhase::Victory: return "VICTORY";
        case CombatPhase::Defeat: return "DEFEAT";
    }
    return "UNKNOWN";
}

bool HasStatus(const std::vector<StatusEffect>& statuses, StatusType wanted) {
    return std::any_of(statuses.begin(), statuses.end(), [wanted](const StatusEffect& status) {
        return status.type == wanted && status.stacks > 0 && status.duration > 0;
    });
}

int AmmoCapacity(const PlayerState& player) {
    int capacity = player.maxAmmo;
    for (const std::string& accessoryId : player.accessoryIds) {
        if (const AccessoryDef* accessory = GetAccessoryDef(accessoryId)) {
            capacity += accessory->ammoBonus;
        }
    }
    return std::max(0, capacity);
}

std::string CardList(const std::vector<CardInstance>& cards, bool reverseOrder = false) {
    if (cards.empty()) return "(empty)";
    std::string text;
    const std::size_t shown = std::min<std::size_t>(cards.size(), 8U);
    for (std::size_t i = 0; i < shown; ++i) {
        const std::size_t index = reverseOrder ? cards.size() - i - 1U : i;
        const CardInstance& instance = cards[index];
        const CardDef* definition = GetCardDef(instance.cardId);
        if (!text.empty()) text += " > ";
        text += definition != nullptr ? definition->id : instance.cardId;
        if (instance.upgraded) text += "+";
    }
    if (cards.size() > shown) text += " > ...";
    return text;
}

struct MapTelemetryRow {
    const MapNode* node = nullptr;
    float x = 0.0f;
    float y = 0.0f;
    int incoming = 0;
};

std::vector<MapTelemetryRow> BuildMapRows(const DagMapData& map) {
    std::vector<std::vector<const MapNode*>> layers(static_cast<std::size_t>(std::max(0, map.layerCount)));
    for (const MapNode& node : map.nodes) {
        if (node.layer >= 0 && node.layer < map.layerCount) {
            layers[static_cast<std::size_t>(node.layer)].push_back(&node);
        }
    }
    for (auto& layer : layers) {
        std::sort(layer.begin(), layer.end(), [](const MapNode* left, const MapNode* right) {
            return left->col < right->col;
        });
    }

    const float screenWidth = static_cast<float>(GetScreenWidth());
    const float screenHeight = static_cast<float>(GetScreenHeight());
    const float boundsX = 20.0f;
    const float boundsY = 98.0f;
    const float boundsWidth = screenWidth - 40.0f;
    const float boundsHeight = screenHeight - 116.0f;
    const float plotLeft = boundsX + 100.0f;
    const float plotRight = boundsX + boundsWidth - 74.0f;
    const float plotTop = boundsY + 72.0f;
    const float plotBottom = boundsY + boundsHeight - 133.0f;
    const float layerSpan = std::max(0.0f, plotBottom - plotTop);
    const float denominator = static_cast<float>(std::max(1, map.layerCount - 1));
    const float rowWidth = plotRight - plotLeft;

    std::vector<MapTelemetryRow> rows;
    rows.reserve(map.nodes.size());
    for (int layer = 0; layer < map.layerCount; ++layer) {
        const auto& nodes = layers[static_cast<std::size_t>(layer)];
        for (std::size_t index = 0; index < nodes.size(); ++index) {
            const MapNode* node = nodes[index];
            int incoming = 0;
            for (const MapNode& source : map.nodes) {
                if (std::find(source.nextNodeIds.begin(), source.nextNodeIds.end(), node->id) !=
                    source.nextNodeIds.end()) ++incoming;
            }
            const float slot = static_cast<float>(index + 1U) /
                               static_cast<float>(nodes.size() + 1U);
            rows.push_back({node, plotLeft + rowWidth * slot,
                plotTop + layerSpan * static_cast<float>(layer) / denominator, incoming});
        }
    }
    return rows;
}

void DrawMapMonitor(const GameState& state) {
    const std::vector<MapTelemetryRow> rows = BuildMapRows(state.map);
    const float screenWidth = static_cast<float>(GetScreenWidth());
    const float screenHeight = static_cast<float>(GetScreenHeight());
    const float x = std::max(8.0f, screenWidth - 500.0f);
    const float y = 96.0f;
    const float width = std::min(492.0f, screenWidth - x - 8.0f);
    const float availableHeight = screenHeight - y - 10.0f;
    const float rowHeight = 15.0f;
    const std::size_t visibleRows = static_cast<std::size_t>(std::max(0.0f,
        std::floor((availableHeight - 70.0f) / rowHeight)));
    const std::size_t rowCount = std::min(rows.size(), visibleRows);
    const float height = std::min(availableHeight, 65.0f + static_cast<float>(rowCount) * rowHeight);
    DrawPanel({x, y, width, height}, true);

    std::size_t edgeCount = 0;
    for (const MapNode& node : state.map.nodes) edgeCount += node.nextNodeIds.size();
    Label("F1 // DAG TELEMETRY", {x + 12.0f, y + 8.0f}, 15.0f, Theme::Green);
    Label(TextFormat("LAYERS %d  NODES %d  EDGES %d", state.map.layerCount,
                     static_cast<int>(state.map.nodes.size()), static_cast<int>(edgeCount)),
          {x + 12.0f, y + 29.0f}, 12.0f, Theme::Text);
    Label("ID  LAYER/COL      PIXEL (X,Y)      EDGES IN>OUT",
          {x + 12.0f, y + 48.0f}, 11.0f, Theme::MutedText);

    for (std::size_t index = 0; index < rowCount; ++index) {
        const MapTelemetryRow& row = rows[index];
        const float rowY = y + 64.0f + static_cast<float>(index) * rowHeight;
        const Color color = row.node->id == state.map.currentNodeId ? Theme::Amber : Theme::Text;
        Label(TextFormat("%02d    %d/%d      (%4.0f,%3.0f)         %d > %d",
                         row.node->id, row.node->layer, row.node->col, row.x, row.y,
                         row.incoming, static_cast<int>(row.node->nextNodeIds.size())),
              {x + 12.0f, rowY}, 11.0f, color);
    }
    if (rowCount < rows.size()) {
        Label(TextFormat("... %d more nodes", static_cast<int>(rows.size() - rowCount)),
              {x + 12.0f, y + height - 16.0f}, 11.0f, Theme::Amber);
    }
}

void DrawCombatMonitor(const GameState& state) {
    const CombatState& combat = state.combat;
    const float screenWidth = static_cast<float>(GetScreenWidth());
    const float screenHeight = static_cast<float>(GetScreenHeight());
    const float x = std::max(8.0f, screenWidth - 480.0f);
    const float y = 96.0f;
    const float width = std::min(472.0f, screenWidth - x - 8.0f);
    const float height = std::min(570.0f, screenHeight - y - 8.0f);
    DrawPanel({x, y, width, height}, true);

    Label("F1 // COMBAT TELEMETRY", {x + 12.0f, y + 8.0f}, 15.0f, Theme::Green);
    Label(TextFormat("FSM %s  DEPTH %d  TURN %d  AP %d/%d  AMMO %d/%d",
                     CombatPhaseName(combat.phase), combat.depth, combat.turnNumber,
                     combat.ap, combat.maxAp, state.player.ammo, state.player.maxAmmo),
          {x + 12.0f, y + 30.0f}, 11.0f, Theme::Text);
    Label(TextFormat("DECK DRAW %d | HAND %d | DISCARD %d | EXHAUST %d",
                     static_cast<int>(combat.pile.drawPile.size()),
                     static_cast<int>(combat.pile.hand.size()),
                     static_cast<int>(combat.pile.discardPile.size()),
                     static_cast<int>(combat.pile.exhaustPile.size())),
          {x + 12.0f, y + 48.0f}, 11.0f, Theme::Cyan);

    float rowY = y + 69.0f;
    const auto drawZone = [&rowY, x](const char* name, const std::vector<CardInstance>& cards,
                                     bool reverse) {
        Label(name, {x + 12.0f, rowY}, 11.0f, Theme::Amber);
        Label(CardList(cards, reverse), {x + 92.0f, rowY}, 11.0f, Theme::Text);
        rowY += 18.0f;
    };
    drawZone("DRAW (TOP)", combat.pile.drawPile, true);
    drawZone("HAND", combat.pile.hand, false);
    drawZone("DISCARD", combat.pile.discardPile, true);
    drawZone("EXHAUST", combat.pile.exhaustPile, false);

    DrawLineEx({x + 10.0f, rowY + 2.0f}, {x + width - 10.0f, rowY + 2.0f}, 1.0f, Theme::Border);
    rowY += 10.0f;
    Label("DAMAGE PIPELINE", {x + 12.0f, rowY}, 13.0f, Theme::Amber);
    rowY += 20.0f;

    const CardInstance* instance = nullptr;
    if (combat.selectedHandIndex >= 0 &&
        static_cast<std::size_t>(combat.selectedHandIndex) < combat.pile.hand.size()) {
        instance = &combat.pile.hand[static_cast<std::size_t>(combat.selectedHandIndex)];
    } else if (!combat.pile.hand.empty()) {
        instance = &combat.pile.hand.front();
    }
    const EnemyInstance* target = nullptr;
    for (const EnemyInstance& enemy : combat.enemies) {
        if (enemy.hp > 0) { target = &enemy; break; }
    }

    if (instance == nullptr) {
        Label("No card in hand; pipeline uses quick-shot baseline.",
              {x + 12.0f, rowY}, 11.0f, Theme::MutedText);
        rowY += 18.0f;
    } else if (const CardDef* base = GetCardDef(instance->cardId)) {
        const CardDef card = GetEffectiveCardDef(*base, instance->upgraded);
        int weaponBonus = 0;
        float critChance = 0.0f;
        if (const WeaponDef* weapon = GetWeaponDef(state.player.weaponId)) {
            weaponBonus += weapon->bonusDamage;
            critChance += weapon->critChance;
        }
        for (const std::string& perkId : state.player.perkIds) {
            if (const PerkDef* perk = GetPerkDef(perkId)) {
                if (perk->effect == PerkEffect::BonusDamage) weaponBonus += perk->magnitude;
                else if (perk->effect == PerkEffect::CritChance) {
                    critChance += static_cast<float>(perk->magnitude) / 100.0f;
                }
            }
        }
        for (const std::string& accessoryId : state.player.accessoryIds) {
            if (const AccessoryDef* accessory = GetAccessoryDef(accessoryId)) {
                critChance += accessory->critBonus;
            }
        }
        critChance = std::clamp(critChance, 0.0f, 1.0f);
        const bool suppressed = HasStatus(combat.playerStatuses, StatusType::Suppressed);
        const bool armorBreak = target != nullptr && HasStatus(target->statuses, StatusType::ArmorBreak);
        int normal = card.damage + weaponBonus;
        if (suppressed) normal = static_cast<int>(std::floor(normal * 0.7f));
        if (armorBreak) normal = static_cast<int>(std::floor(normal * 1.35f));
        const int critical = static_cast<int>(std::floor(normal * 1.5f));
        const int armor = target != nullptr && !card.ignoreArmor ? target->armor : 0;
        const int hpDamage = std::max(0, normal - armor);
        const int critHpDamage = std::max(0, critical - armor);

        Label(TextFormat("CARD %s%s  BASE %d + WEAPON/PERK %d = %d",
                         card.id.c_str(), instance->upgraded ? "+" : "", card.damage,
                         weaponBonus, card.damage + weaponBonus),
              {x + 12.0f, rowY}, 11.0f, Theme::Text);
        rowY += 17.0f;
        Label(TextFormat("SUPPRESSED x0.70: %s  |  ARMOR BREAK x1.35: %s",
                         suppressed ? "yes" : "no", armorBreak ? "yes" : "no"),
              {x + 12.0f, rowY}, 11.0f, Theme::MutedText);
        rowY += 17.0f;
        Label(TextFormat("NORMAL %d x%d  |  CRIT %d (%.0f%%)  |  TARGET ARMOR %d%s",
                         normal, std::max(1, card.hits), critical, critChance * 100.0f,
                         armor, card.ignoreArmor ? " (ignored)" : ""),
              {x + 12.0f, rowY}, 11.0f, Theme::Cyan);
        rowY += 17.0f;
        Label(TextFormat("HP DAMAGE / HIT %d  |  CRIT HP DAMAGE / HIT %d",
                         hpDamage, critHpDamage),
              {x + 12.0f, rowY}, 11.0f, Theme::Green);
        rowY += 20.0f;
    } else {
        Label("Selected card has no data definition.", {x + 12.0f, rowY}, 11.0f, Theme::Red);
        rowY += 18.0f;
    }

    const std::size_t logCount = std::min<std::size_t>(3U, combat.battleLog.size());
    Label("RECENT BATTLE LOG", {x + 12.0f, rowY}, 11.0f, Theme::Amber);
    rowY += 16.0f;
    for (std::size_t i = 0; i < logCount; ++i) {
        const std::string& line = combat.battleLog[combat.battleLog.size() - logCount + i];
        Label(line, {x + 12.0f, rowY}, 10.0f, Theme::MutedText);
        rowY += 14.0f;
    }
}

} // namespace

void DevTools::DrawF1(const GameState& state) const {
    if (state.screen == ScreenState::Map) DrawMapMonitor(state);
    else if (state.screen == ScreenState::Combat) DrawCombatMonitor(state);
    else {
        const float x = std::max(8.0f, static_cast<float>(GetScreenWidth()) - 420.0f);
        DrawPanel({x, 96.0f, 410.0f, 74.0f}, true);
        Label("F1 // RUN MONITOR", {x + 12.0f, 105.0f}, 15.0f, Theme::Green);
        Label(TextFormat("STATE %d  SEED %s  NODE %d", static_cast<int>(state.screen),
                         state.seed.c_str(), state.map.currentNodeId),
              {x + 12.0f, 132.0f}, 11.0f, Theme::Text);
    }
}

DevToolAction DevTools::DrawF2(GameState& state, Rng& rng) {
    const float screenWidth = static_cast<float>(GetScreenWidth());
    const float x = std::max(8.0f, screenWidth - 370.0f);
    const float y = 94.0f;
    const float width = std::min(360.0f, screenWidth - x - 8.0f);
    DrawPanel({x, y, width, 390.0f}, true);
    Label("F2 // DEMO & TEST CONSOLE", {x + 12.0f, y + 10.0f}, 15.0f, Theme::Amber);

    if (DrawButton({x + 12.0f, y + 38.0f, width - 24.0f, 34.0f}, u8"執行自動化測試")) {
        lastTestExitCode_ = RunSelfTests();
        hasRunTests_ = true;
    }
    if (DrawButton({x + 12.0f, y + 80.0f, (width - 30.0f) * 0.5f, 34.0f}, u8"金錢 +100")) {
        state.player.money = state.player.money > std::numeric_limits<int>::max() - 100
            ? std::numeric_limits<int>::max() : state.player.money + 100;
    }
    if (DrawButton({x + 18.0f + (width - 30.0f) * 0.5f, y + 80.0f,
                    (width - 30.0f) * 0.5f, 34.0f}, u8"回滿生命／護甲／彈藥")) {
        state.player.hp = std::max(0, state.player.maxHp);
        state.player.armor = std::max(0, state.player.maxArmor);
        state.player.ammo = AmmoCapacity(state.player);
        if (state.screen == ScreenState::Combat &&
            state.combat.phase == CombatPhase::PlayerTurn) {
            state.combat.ap = state.combat.maxAp;
        }
    }

    const bool mayDrawCombat = state.screen == ScreenState::Combat &&
        state.combat.phase == CombatPhase::PlayerTurn;
    if (DrawButton({x + 12.0f, y + 122.0f, width - 24.0f, 34.0f},
                   u8"戰鬥作弊：補滿 AP 並抽 5 張牌", mayDrawCombat)) {
        state.combat.ap = state.combat.maxAp;
        DrawCards(state.combat.pile, 5U, rng);
    }

    const bool hasMap = state.screen == ScreenState::Map && !state.map.nodes.empty();
    if (DrawButton({x + 12.0f, y + 164.0f, width - 24.0f, 34.0f},
                   u8"直接進入 Boss 測試戰", hasMap)) {
        return DevToolAction::StartBossTest;
    }

    Label("CHEATS ARE NOT SAVED AUTOMATICALLY", {x + 12.0f, y + 207.0f}, 10.0f, Theme::MutedText);
    Label("LATEST TEST RESULTS", {x + 12.0f, y + 230.0f}, 12.0f, Theme::Cyan);
    if (!hasRunTests_) {
        Label("Press the test button to run all suites.", {x + 12.0f, y + 253.0f}, 11.0f, Theme::MutedText);
    } else {
        const auto& results = LastSelfTestResults();
        float rowY = y + 252.0f;
        for (const SelfTestResult& result : results) {
            const char* status = result.passed ? "PASS" : "FAIL";
            Label(TextFormat("[%s] %s", status, result.name.c_str()),
                  {x + 12.0f, rowY}, 10.0f, result.passed ? Theme::Green : Theme::Red);
            rowY += 17.0f;
        }
        Label(TextFormat("EXIT CODE %d", lastTestExitCode_),
              {x + 12.0f, y + 363.0f}, 11.0f,
              lastTestExitCode_ == 0 ? Theme::Green : Theme::Red);
    }
    return DevToolAction::None;
}

} // namespace pz

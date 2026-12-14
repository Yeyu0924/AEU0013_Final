#include "ui/CombatView.hpp"

#include "data/GameData.hpp"
#include "ui/Renderer.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace pz {
namespace {

// ---------------------------------------------------------------------------
// Drawing helpers (same pattern as MapView).
// ---------------------------------------------------------------------------

Color WithAlpha(Color color, unsigned char alpha) {
    color.a = alpha;
    return color;
}

void DrawLabel(const std::string& text, Vector2 position, float size, Color tint) {
    DrawTextEx(RendererFont(), text.c_str(), position, size, 1.0f, tint);
}

// ---------------------------------------------------------------------------
// UTF-8 aware text helpers: CJK descriptions have no spaces, so wrapping and
// truncation happen per codepoint.
// ---------------------------------------------------------------------------

std::vector<std::string> DecodeUtf8(const std::string& text) {
    std::vector<std::string> characters;
    std::size_t index = 0;
    while (index < text.size()) {
        const unsigned char lead = static_cast<unsigned char>(text[index]);
        std::size_t length = 1;
        if ((lead & 0xE0U) == 0xC0U) length = 2;
        else if ((lead & 0xF0U) == 0xE0U) length = 3;
        else if ((lead & 0xF8U) == 0xF0U) length = 4;
        if (index + length > text.size()) length = text.size() - index;
        characters.push_back(text.substr(index, length));
        index += length;
    }
    return characters;
}

std::vector<std::string> WrapText(const std::string& text, float size, float maxWidth) {
    std::vector<std::string> lines;
    std::string line;
    for (const std::string& character : DecodeUtf8(text)) {
        if (character == "\n") {
            lines.push_back(line);
            line.clear();
            continue;
        }
        const std::string candidate = line + character;
        if (!line.empty() &&
            MeasureTextEx(RendererFont(), candidate.c_str(), size, 1.0f).x > maxWidth) {
            lines.push_back(line);
            line = character;
        } else {
            line = candidate;
        }
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

std::string FitText(const std::string& text, float size, float maxWidth) {
    if (MeasureTextEx(RendererFont(), text.c_str(), size, 1.0f).x <= maxWidth) return text;
    std::string result;
    for (const std::string& character : DecodeUtf8(text)) {
        const std::string candidate = result + character + u8"…";
        if (MeasureTextEx(RendererFont(), candidate.c_str(), size, 1.0f).x > maxWidth) break;
        result += character;
    }
    return result + u8"…";
}

// ---------------------------------------------------------------------------
// Labels and colors.
// ---------------------------------------------------------------------------

const char* StatusName(StatusType type) {
    switch (type) {
        case StatusType::ArmorBreak: return u8"破甲";
        case StatusType::Bleed: return u8"流血";
        case StatusType::Suppressed: return u8"壓制";
        case StatusType::Blinded: return u8"致盲";
        case StatusType::Evade: return u8"閃避";
    }
    return u8"?";
}

Color CategoryColor(CardCategory category) {
    switch (category) {
        case CardCategory::Attack: return Theme::Red;
        case CardCategory::Defense: return Theme::Cyan;
        case CardCategory::Tactical: return Theme::Amber;
    }
    return Theme::MutedText;
}

Color IntentColor(const EnemyInstance& enemy) {
    switch (enemy.currentIntent.type) {
        case IntentType::Attack: return Theme::Red;
        case IntentType::HeavyCharge: return enemy.isCharging ? Theme::Red : Theme::Amber;
        case IntentType::Defend: return Theme::Cyan;
        case IntentType::Heal: return Theme::Green;
        case IntentType::Debuff: return Color{196, 146, 255, 255};
        case IntentType::Summon: return Theme::Amber;
    }
    return Theme::MutedText;
}

std::string StatusSummary(const std::vector<StatusEffect>& statuses) {
    std::string summary;
    for (const StatusEffect& status : statuses) {
        if (status.stacks <= 0) continue;
        if (!summary.empty()) summary += u8" ";
        summary += std::string(StatusName(status.type)) + u8"×" + std::to_string(status.stacks);
    }
    return summary;
}

std::string IntentHint(const EnemyInstance& enemy) {
    const EnemyIntent& intent = enemy.currentIntent;
    switch (intent.type) {
        case IntentType::Attack:
            return intent.label + u8"（" + std::to_string(intent.value) + u8" 傷害）";
        case IntentType::HeavyCharge:
            return std::string(enemy.isCharging ? u8"蓄力中：" : u8"蓄力：") + intent.label +
                   u8"（" + std::to_string(intent.value) + u8" 傷害）";
        case IntentType::Defend:
            return intent.label + u8"（+" + std::to_string(intent.value) + u8" 護甲）";
        case IntentType::Heal:
            return intent.label + u8"（+" + std::to_string(intent.value) + u8" 生命）";
        case IntentType::Debuff:
            return intent.label + u8"（壓制）";
        case IntentType::Summon:
            return intent.label + u8"（增援）";
    }
    return intent.label;
}

// Mirrors the engine's ammo capacity: base max ammo + accessory bonuses.
int AmmoCapacity(const PlayerState& player) {
    int capacity = player.maxAmmo;
    for (const std::string& accessoryId : player.accessoryIds) {
        if (const AccessoryDef* accessory = GetAccessoryDef(accessoryId)) {
            capacity += accessory->ammoBonus;
        }
    }
    return capacity;
}

// ---------------------------------------------------------------------------
// Section drawing.
// ---------------------------------------------------------------------------

void DrawEnemySlot(Rectangle bounds, const EnemyInstance& enemy, bool hovered) {
    const bool dead = enemy.hp <= 0;
    DrawPanel(bounds, !dead && hovered);

    if (dead) {
        DrawRectangleRec(bounds, WithAlpha(Theme::Background, 200));
        const std::string label = u8"已擊斃";
        const Vector2 textSize = MeasureTextEx(RendererFont(), label.c_str(), 18.0f, 1.0f);
        DrawLabel(label,
                  {bounds.x + (bounds.width - textSize.x) * 0.5f,
                   bounds.y + (bounds.height - textSize.y) * 0.5f},
                  18.0f, Theme::MutedText);
        return;
    }

    DrawLabel(FitText(enemy.name, 15.0f, bounds.width - 24.0f),
              {bounds.x + 12.0f, bounds.y + 10.0f}, 15.0f, Theme::Text);

    DrawHealthArmorBar({bounds.x + 12.0f, bounds.y + 36.0f, bounds.width - 24.0f, 18.0f},
                       enemy.hp, enemy.maxHp, 0, 0);

    std::string hpLine = u8"HP " + std::to_string(std::max(0, enemy.hp)) +
                         u8"/" + std::to_string(enemy.maxHp);
    if (enemy.armor > 0) hpLine += u8"   護甲 " + std::to_string(enemy.armor);
    DrawLabel(hpLine, {bounds.x + 12.0f, bounds.y + 60.0f}, 13.0f, Theme::MutedText);

    const std::string statuses = StatusSummary(enemy.statuses);
    if (!statuses.empty()) {
        DrawLabel(FitText(statuses, 13.0f, bounds.width - 24.0f),
                  {bounds.x + 12.0f, bounds.y + 84.0f}, 13.0f, Theme::Amber);
    }

    DrawLabel(FitText(IntentHint(enemy), 13.0f, bounds.width - 24.0f),
              {bounds.x + 12.0f, bounds.y + bounds.height - 30.0f}, 13.0f,
              IntentColor(enemy));
}

void DrawHandCard(Rectangle bounds, const CardDef& card, bool selected, bool playable) {
    DrawPanel(bounds, selected && playable);

    // Category stripe.
    DrawRectangleRec({bounds.x + 1.0f, bounds.y + 1.0f, bounds.width - 2.0f, 5.0f},
                     CategoryColor(card.category));

    DrawLabel(FitText(card.name, 14.0f, bounds.width - 20.0f),
              {bounds.x + 10.0f, bounds.y + 12.0f}, 14.0f, Theme::Text);

    // Cost badges.
    float costX = bounds.x + 10.0f;
    if (card.apCost > 0) {
        const std::string apText = u8"AP " + std::to_string(card.apCost);
        DrawLabel(apText, {costX, bounds.y + 34.0f}, 12.0f, Theme::Amber);
        costX += MeasureTextEx(RendererFont(), apText.c_str(), 12.0f, 1.0f).x + 10.0f;
    }
    if (card.ammoCost > 0) {
        DrawLabel(u8"彈 " + std::to_string(card.ammoCost),
                  {costX, bounds.y + 34.0f}, 12.0f, Theme::Cyan);
    }

    // Description, wrapped to at most 4 lines.
    std::vector<std::string> lines = WrapText(card.description, 12.0f, bounds.width - 20.0f);
    if (lines.size() > 4) {
        lines.resize(4);
        lines.back() = FitText(lines.back(), 12.0f, bounds.width - 34.0f) + u8"…";
    }
    float lineY = bounds.y + 54.0f;
    for (const std::string& line : lines) {
        DrawLabel(line, {bounds.x + 10.0f, lineY}, 12.0f, Theme::MutedText);
        lineY += 15.0f;
    }

    if (!playable) DrawRectangleRec(bounds, WithAlpha(Theme::Background, 140));
}

void DrawPlayerPanel(Rectangle bounds, const GameState& state) {
    DrawPanel(bounds);
    const PlayerState& player = state.player;
    const CombatState& combat = state.combat;

    DrawLabel(player.callsign, {bounds.x + 14.0f, bounds.y + 10.0f}, 16.0f, Theme::Text);

    DrawHealthArmorBar({bounds.x + 14.0f, bounds.y + 36.0f, bounds.width - 28.0f, 20.0f},
                       player.hp, player.maxHp, player.armor, player.maxArmor);
    DrawLabel(u8"HP " + std::to_string(player.hp) + u8"/" + std::to_string(player.maxHp) +
                  u8"   護甲 " + std::to_string(player.armor) + u8"/" +
                  std::to_string(player.maxArmor),
              {bounds.x + 14.0f, bounds.y + 62.0f}, 13.0f, Theme::MutedText);

    // Action points as pips.
    DrawLabel(u8"行動點", {bounds.x + 14.0f, bounds.y + 88.0f}, 13.0f, Theme::MutedText);
    for (int i = 0; i < combat.maxAp; ++i) {
        const float centerX = bounds.x + 84.0f + i * 22.0f;
        const float centerY = bounds.y + 95.0f;
        DrawCircleV({centerX, centerY}, 7.0f,
                    i < combat.ap ? Theme::Amber : Theme::PanelRaised);
        DrawCircleLines(static_cast<int>(centerX), static_cast<int>(centerY), 7.0f,
                        Theme::Border);
    }

    const WeaponDef* weapon = GetWeaponDef(player.weaponId);
    DrawLabel(u8"彈藥 " + std::to_string(player.ammo) + u8"/" + std::to_string(AmmoCapacity(player)) +
                  (weapon != nullptr ? u8"   " + weapon->name : std::string()),
              {bounds.x + 14.0f, bounds.y + 114.0f}, 13.0f, Theme::MutedText);

    const std::string statuses = StatusSummary(combat.playerStatuses);
    if (!statuses.empty()) {
        DrawLabel(FitText(u8"狀態 " + statuses, 13.0f, bounds.width - 28.0f),
                  {bounds.x + 14.0f, bounds.y + 140.0f}, 13.0f, Theme::Amber);
    }
}

void DrawBattleLog(Rectangle bounds, const CombatState& combat) {
    DrawPanel(bounds);
    DrawLabel(u8"戰鬥日誌", {bounds.x + 14.0f, bounds.y + 10.0f}, 15.0f, Theme::MutedText);

    const std::size_t visible = std::min<std::size_t>(combat.battleLog.size(), 7);
    for (std::size_t i = 0; i < visible; ++i) {
        const std::string& line = combat.battleLog[combat.battleLog.size() - visible + i];
        const bool newest = i + 1 == visible;
        DrawLabel(FitText(line, 14.0f, bounds.width - 28.0f),
                  {bounds.x + 14.0f, bounds.y + 36.0f + static_cast<float>(i) * 21.0f},
                  14.0f, newest ? Theme::Text : Theme::MutedText);
    }
}

} // namespace

CombatViewResult CombatView::Draw(GameState& state, CombatEngine& engine, Rng& rng) {
    CombatState& combat = state.combat;
    const float screenWidth = static_cast<float>(GetScreenWidth());
    const float margin = 24.0f;
    const float gap = 14.0f;

    // Layout: enemy row on top, player panel + battle log in the middle,
    // hand and action panel at the bottom (below the 84px HUD).
    const Rectangle enemyRow{margin, 96.0f, screenWidth - margin * 2.0f, 204.0f};
    const Rectangle playerPanel{margin, 312.0f, 372.0f, 188.0f};
    const Rectangle logPanel{playerPanel.x + playerPanel.width + gap, 312.0f,
                             screenWidth - margin * 2.0f - playerPanel.width - gap, 188.0f};
    const Rectangle actionPanel{screenWidth - margin - 198.0f, 512.0f, 198.0f, 184.0f};
    const Rectangle handArea{margin, 512.0f,
                             actionPanel.x - gap - margin, 184.0f};

    const std::size_t enemyCount = combat.enemies.size();
    const std::size_t handSize = combat.pile.hand.size();
    const bool playerTurn =
        combat.phase == CombatPhase::PlayerTurn && !CombatEngine::IsOver(combat);

    // Enemy slots: fixed width, centered as a group (engine caps enemies at 4).
    std::vector<Rectangle> enemyRects;
    enemyRects.reserve(enemyCount);
    if (enemyCount > 0) {
        const float slotWidth = 297.0f;
        const float totalWidth =
            enemyCount * slotWidth + static_cast<float>(enemyCount - 1) * gap;
        const float startX = (screenWidth - totalWidth) * 0.5f;
        for (std::size_t i = 0; i < enemyCount; ++i) {
            enemyRects.push_back({startX + i * (slotWidth + gap), enemyRow.y, slotWidth,
                                  enemyRow.height});
        }
    }

    // Hand cards: shrink to fit, centered.
    std::vector<Rectangle> cardRects;
    cardRects.reserve(handSize);
    if (handSize > 0) {
        float cardWidth = std::min(196.0f,
                                   (handArea.width - 12.0f * (handSize - 1)) /
                                       static_cast<float>(handSize));
        cardWidth = std::max(80.0f, cardWidth);
        const float totalWidth =
            handSize * cardWidth + static_cast<float>(handSize - 1) * 12.0f;
        const float startX = handArea.x + (handArea.width - totalWidth) * 0.5f;
        for (std::size_t i = 0; i < handSize; ++i) {
            cardRects.push_back({startX + i * (cardWidth + 12.0f), handArea.y + 12.0f,
                                 cardWidth, 160.0f});
        }
    }

    // Selected card definition (for the confirm button).
    CardDef selectedCardDef{};
    const CardDef* selectedCard = nullptr;
    if (combat.selectedHandIndex >= 0 &&
        combat.selectedHandIndex < static_cast<int>(handSize)) {
        const CardInstance& instance =
            combat.pile.hand[static_cast<std::size_t>(combat.selectedHandIndex)];
        if (const CardDef* base = GetCardDef(instance.cardId)) {
            selectedCardDef = GetEffectiveCardDef(*base, instance.upgraded);
            selectedCard = &selectedCardDef;
        }
    }
    const bool needsConfirm =
        playerTurn && selectedCard != nullptr && selectedCard->target != TargetType::SingleEnemy;
    const Rectangle confirmButton{actionPanel.x + 14.0f, actionPanel.y + 108.0f,
                                  actionPanel.width - 28.0f, 34.0f};
    const Rectangle endTurnButton{actionPanel.x + 14.0f, actionPanel.y + 62.0f,
                                  actionPanel.width - 28.0f, 38.0f};

    // --- Input (player turn only) ---
    if (playerTurn) {
        for (std::size_t i = 0; i < handSize; ++i) {
            if (HitboxClicked(cardRects[i])) engine.SelectCard(state, i);
        }
        for (std::size_t i = 0; i < enemyCount; ++i) {
            if (!HitboxClicked(enemyRects[i])) continue;
            if (combat.selectedHandIndex >= 0) {
                engine.PlayCard(state, static_cast<std::size_t>(combat.selectedHandIndex), i,
                                rng);
            } else {
                engine.QuickShot(state, i, rng);
            }
        }
        if (HitboxClicked(endTurnButton)) engine.EndTurn(state, rng);
        if (needsConfirm && HitboxClicked(confirmButton)) {
            // Self/AllEnemies cards ignore the target index.
            engine.PlayCard(state, static_cast<std::size_t>(combat.selectedHandIndex), 0, rng);
        }
    }

    // --- Draw ---
    for (std::size_t i = 0; i < enemyCount; ++i) {
        DrawEnemySlot(enemyRects[i], combat.enemies[i], HitboxHovered(enemyRects[i]));
    }

    DrawPlayerPanel(playerPanel, state);
    DrawBattleLog(logPanel, combat);

    for (std::size_t i = 0; i < handSize; ++i) {
        const CardInstance& instance = combat.pile.hand[i];
        const CardDef* base = GetCardDef(instance.cardId);
        if (base == nullptr) continue;
        const CardDef card = GetEffectiveCardDef(*base, instance.upgraded);
        const bool playable = playerTurn && card.apCost <= combat.ap &&
                              card.ammoCost <= state.player.ammo;
        DrawHandCard(cardRects[i], card, combat.selectedHandIndex == static_cast<int>(i),
                     playable);
    }
    if (handSize == 0) {
        DrawLabel(u8"手牌已空——結束回合以抽取新卡。",
                  {handArea.x + 24.0f, handArea.y + handArea.height * 0.5f - 9.0f}, 15.0f,
                  Theme::MutedText);
    }

    // Action panel.
    DrawPanel(actionPanel);
    DrawLabel(u8"回合 " + std::to_string(combat.turnNumber),
              {actionPanel.x + 14.0f, actionPanel.y + 12.0f}, 15.0f, Theme::Text);
    DrawLabel(u8"敵方 " + std::to_string(CombatEngine::LivingEnemyCount(combat)) +
                  u8" 存活",
              {actionPanel.x + 14.0f, actionPanel.y + 36.0f}, 13.0f, Theme::MutedText);
    DrawButton(endTurnButton, u8"結束回合", playerTurn);
    if (needsConfirm) DrawButton(confirmButton, u8"打出卡牌", true);

    DrawLabel(u8"抽牌 " + std::to_string(combat.pile.drawPile.size()) +
                  u8"  棄牌 " + std::to_string(combat.pile.discardPile.size()) +
                  u8"  消耗 " + std::to_string(combat.pile.exhaustPile.size()),
              {actionPanel.x + 14.0f, actionPanel.y + 152.0f}, 12.0f, Theme::MutedText);

    if (CombatEngine::IsOver(combat)) {
        return combat.phase == CombatPhase::Victory ? CombatViewResult::Victory
                                                    : CombatViewResult::Defeat;
    }
    return CombatViewResult::None;
}

} // namespace pz
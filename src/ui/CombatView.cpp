#include "ui/CombatView.hpp"

#include "data/GameData.hpp"
#include "engine/Sound.hpp"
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

void DrawOutlinedCardLabel(const std::string& text, Vector2 position, float size, Color tint) {
    const Font& font = RendererFont();
    const Color outline{0, 0, 0, 235};
    constexpr float stroke = 1.0f;
    DrawTextEx(font, text.c_str(), {position.x - stroke, position.y}, size, 1.0f, outline);
    DrawTextEx(font, text.c_str(), {position.x + stroke, position.y}, size, 1.0f, outline);
    DrawTextEx(font, text.c_str(), {position.x, position.y - stroke}, size, 1.0f, outline);
    DrawTextEx(font, text.c_str(), {position.x, position.y + stroke}, size, 1.0f, outline);
    DrawTextEx(font, text.c_str(), position, size, 1.0f, tint);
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

// Mirrors the engine's capacity: weapon/perk max ammo plus accessory bonuses.
int AmmoCapacity(const PlayerState& player) {
    int capacity = player.maxAmmo;
    for (const std::string& accessoryId : player.accessoryIds) {
        if (const AccessoryDef* accessory = GetAccessoryDef(accessoryId)) {
            capacity += accessory->ammoBonus;
        }
    }
    return std::max(0, capacity);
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

    const EnemyDef* definition = GetEnemyDef(enemy.defId);
    const int maxArmor = definition != nullptr ? std::max(definition->startArmor, enemy.armor)
                                                : std::max(0, enemy.armor);
    DrawHealthArmorBar({bounds.x + 12.0f, bounds.y + 36.0f, bounds.width - 24.0f, 18.0f},
                       enemy.hp, enemy.maxHp, enemy.armor, maxArmor);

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

void DrawCardGlyph(CardCategory category, Vector2 center, float size, Color tint) {
    const float half = size * 0.5f;
    if (category == CardCategory::Attack) {
        DrawCircleLines(static_cast<int>(center.x), static_cast<int>(center.y), half * 0.72f, tint);
        DrawCircleV(center, half * 0.16f, tint);
        DrawLineEx({center.x - half, center.y}, {center.x + half, center.y}, 1.5f, tint);
        DrawLineEx({center.x, center.y - half}, {center.x, center.y + half}, 1.5f, tint);
    } else if (category == CardCategory::Defense) {
        const Vector2 top{center.x, center.y - half};
        const Vector2 left{center.x - half * 0.82f, center.y - half * 0.48f};
        const Vector2 right{center.x + half * 0.82f, center.y - half * 0.48f};
        const Vector2 bottom{center.x, center.y + half};
        DrawTriangle(top, left, right, Fade(tint, 0.35f));
        DrawTriangle(left, bottom, right, Fade(tint, 0.35f));
        DrawLineEx(top, left, 1.5f, tint);
        DrawLineEx(top, right, 1.5f, tint);
        DrawLineEx(left, bottom, 1.5f, tint);
        DrawLineEx(right, bottom, 1.5f, tint);
    } else {
        const Vector2 a{center.x + half * 0.12f, center.y - half};
        const Vector2 b{center.x - half * 0.48f, center.y + half * 0.08f};
        const Vector2 c{center.x - half * 0.04f, center.y + half * 0.08f};
        const Vector2 d{center.x - half * 0.18f, center.y + half};
        const Vector2 e{center.x + half * 0.5f, center.y - half * 0.1f};
        DrawTriangle(a, b, e, tint);
        DrawTriangle(b, c, d, tint);
        DrawTriangle(c, e, d, tint);
    }
}

std::string CardFooter(const CardDef& card) {
    std::string value;
    if (card.damage > 0) value = u8"傷害 " + std::to_string(card.damage) + u8"×" + std::to_string(card.hits);
    if (card.healing > 0) value += (value.empty() ? "" : "  |  ") + std::string(u8"治療 ") + std::to_string(card.healing);
    if (card.armorGain > 0) value += (value.empty() ? "" : "  |  ") + std::string(u8"護甲 +") + std::to_string(card.armorGain);
    if (card.reloadFull) value += (value.empty() ? "" : "  |  ") + std::string(u8"補滿彈匣");
    if (card.drawCards > 0) value += (value.empty() ? "" : "  |  ") + std::string(u8"抽 ") + std::to_string(card.drawCards);
    return value.empty() ? card.description : value;
}

void DrawHandCard(Rectangle bounds, const CardDef& card, bool selected, bool playable,
                  bool targeting) {
    const Color accent = CategoryColor(card.category);
    const float roundness = 0.09f;
    DrawRectangleRounded({bounds.x + 3.0f, bounds.y + 5.0f, bounds.width, bounds.height},
                         roundness, 8, Color{0, 0, 0, 145});
    DrawRectangleRounded(bounds, roundness, 8, Color{12, 19, 27, 255});
    DrawRectangleGradientV(static_cast<int>(bounds.x + 2.0f), static_cast<int>(bounds.y + 2.0f),
                           static_cast<int>(bounds.width - 4.0f), static_cast<int>(bounds.height - 4.0f),
                           Fade(accent, 38), Color{12, 19, 27, 255});
    DrawRectangleRoundedLinesEx(bounds, roundness, 8,
        targeting ? 3.0f : (selected ? 2.2f : 1.1f),
        targeting ? Theme::Amber : (selected ? accent : Theme::Border));
    DrawRectangleRounded({bounds.x + 2.0f, bounds.y + 8.0f, 4.0f, bounds.height - 16.0f},
                         0.5f, 4, accent);

    DrawOutlinedCardLabel(FitText(card.name, 16.5f, bounds.width - 48.0f),
                          {bounds.x + 12.0f, bounds.y + 10.0f}, 16.5f,
                          selected ? Theme::Text : Fade(Theme::Text, 0.96f));
    DrawCardGlyph(card.category, {bounds.x + bounds.width - 20.0f, bounds.y + 21.0f},
                  16.0f, accent);

    float costX = bounds.x + 12.0f;
    if (card.apCost > 0) {
        const std::string cost = "AP " + std::to_string(card.apCost);
        const float badgeWidth = MeasureTextEx(RendererFont(), cost.c_str(), 12.0f, 1.0f).x + 14.0f;
        DrawRectangleRounded({costX, bounds.y + 33.0f, badgeWidth, 20.0f}, 0.35f, 6,
                             Color{69, 48, 23, 235});
        DrawOutlinedCardLabel(cost, {costX + 7.0f, bounds.y + 36.0f}, 12.0f, Theme::Amber);
        costX += badgeWidth + 6.0f;
    }
    if (card.ammoCost > 0) {
        const std::string cost = u8"彈藥 " + std::to_string(card.ammoCost);
        const float badgeWidth = MeasureTextEx(RendererFont(), cost.c_str(), 12.0f, 1.0f).x + 14.0f;
        DrawRectangleRounded({costX, bounds.y + 33.0f, badgeWidth, 20.0f}, 0.35f, 6,
                             Color{19, 52, 65, 235});
        DrawOutlinedCardLabel(cost, {costX + 7.0f, bounds.y + 36.0f}, 12.0f, Theme::Cyan);
    }

    DrawLineEx({bounds.x + 12.0f, bounds.y + 57.0f},
               {bounds.x + bounds.width - 12.0f, bounds.y + 57.0f},
               1.0f, Fade(accent, 120));
    std::vector<std::string> lines = WrapText(card.description, 14.0f, bounds.width - 24.0f);
    if (lines.size() > 4U) {
        lines.resize(4U);
        lines.back() = FitText(lines.back(), 14.0f, bounds.width - 34.0f) + u8"…";
    }
    float lineY = bounds.y + 63.0f;
    for (const std::string& line : lines) {
        DrawOutlinedCardLabel(line, {bounds.x + 12.0f, lineY}, 14.0f, Theme::MutedText);
        lineY += 15.0f;
    }

    const float footerY = bounds.y + bounds.height - 25.0f;
    DrawLineEx({bounds.x + 12.0f, footerY - 5.0f},
               {bounds.x + bounds.width - 12.0f, footerY - 5.0f},
               1.0f, Fade(Theme::Border, 180));
    DrawOutlinedCardLabel(FitText(CardFooter(card), 11.5f, bounds.width - 24.0f),
                          {bounds.x + 12.0f, footerY}, 11.5f, accent);

    if (targeting) {
        DrawRectangleRounded({bounds.x + 8.0f, bounds.y + 7.0f, bounds.width - 16.0f, 20.0f},
                             0.3f, 6, Fade(Theme::Amber, 235));
        DrawOutlinedCardLabel(u8"選擇目標…", {bounds.x + 14.0f, bounds.y + 9.0f},
                              12.0f, Theme::Background);
    } else if (!playable) {
        DrawRectangleRounded({bounds.x + 8.0f, bounds.y + bounds.height - 48.0f,
                              bounds.width - 16.0f, 18.0f}, 0.3f, 6,
                             Fade(Theme::Background, 180));
        DrawLabel(u8"行動點／彈藥不足", {bounds.x + 13.0f, bounds.y + bounds.height - 46.0f},
                  10.0f, Theme::MutedText);
    }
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
    const int ammoCapacity = std::max(0, AmmoCapacity(player));
    DrawLabel(u8"彈藥 " + std::to_string(player.ammo) + u8"/" + std::to_string(ammoCapacity) +
                  (weapon != nullptr ? u8"   " + weapon->name : std::string()),
              {bounds.x + 14.0f, bounds.y + 114.0f}, 13.0f, Theme::MutedText);
    const int visibleAmmo = std::min(ammoCapacity, 14);
    for (int index = 0; index < visibleAmmo; ++index) {
        const float centerX = bounds.x + 20.0f + static_cast<float>(index) * 22.0f;
        const float centerY = bounds.y + 139.0f;
        DrawCircleV({centerX, centerY}, 5.0f,
                    index < player.ammo ? Theme::Cyan : Theme::PanelRaised);
        DrawCircleLines(static_cast<int>(centerX), static_cast<int>(centerY), 5.0f, Theme::Border);
    }

    const std::string statuses = StatusSummary(combat.playerStatuses);
    if (!statuses.empty()) {
        DrawLabel(FitText(u8"狀態 " + statuses, 13.0f, bounds.width - 28.0f),
                  {bounds.x + 14.0f, bounds.y + 162.0f}, 13.0f, Theme::Amber);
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

void DrawPileOverlay(int pileType, const CombatState& combat, bool& close) {
    const Rectangle bounds{static_cast<float>(GetScreenWidth()) * 0.5f - 270.0f,
                           static_cast<float>(GetScreenHeight()) * 0.5f - 205.0f,
                           540.0f, 410.0f};
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Fade(Theme::Background, 0.82f));
    DrawPanel(bounds, true);
    const std::vector<CardInstance>& cards = pileType == 1 ? combat.pile.drawPile
                                                            : combat.pile.discardPile;
    DrawLabel((pileType == 1 ? u8"抽牌堆" : u8"棄牌堆") +
                  std::string(u8"（") + std::to_string(cards.size()) + u8" 張）",
              {bounds.x + 24.0f, bounds.y + 20.0f}, 22.0f, Theme::Text);
    const std::size_t visible = std::min<std::size_t>(cards.size(), 12U);
    for (std::size_t index = 0; index < visible; ++index) {
        const CardInstance& instance = cards[cards.size() - visible + index];
        const CardDef* definition = GetCardDef(instance.cardId);
        const std::string name = definition != nullptr ? definition->name : instance.cardId;
        DrawLabel(FitText(name + (instance.upgraded ? " +" : ""), 16.0f, bounds.width - 52.0f),
                  {bounds.x + 28.0f, bounds.y + 62.0f + static_cast<float>(index) * 23.0f},
                  16.0f, Theme::MutedText);
    }
    if (cards.size() > visible) {
        DrawLabel(u8"僅顯示最近 12 張。", {bounds.x + 28.0f, bounds.y + 348.0f},
                  13.0f, Theme::MutedText);
    }
    close = DrawButton({bounds.x + bounds.width - 126.0f, bounds.y + bounds.height - 54.0f,
                        98.0f, 36.0f}, u8"關閉") ||
            IsMouseButtonPressed(MOUSE_BUTTON_RIGHT);
}

void TriggerEnemyFeedback(const std::vector<EnemyInstance>& before,
                          const std::vector<EnemyInstance>& after,
                          const std::vector<Rectangle>& enemyRects,
                          Vector2 muzzleStart) {
    bool hit = false;
    for (std::size_t index = 0; index < std::min(before.size(), after.size()); ++index) {
        const int hpDamage = std::max(0, before[index].hp - after[index].hp);
        const int armorDamage = std::max(0, before[index].armor - after[index].armor);
        if (hpDamage == 0 && armorDamage == 0) continue;
        hit = true;
        const Rectangle bounds = index < enemyRects.size() ? enemyRects[index]
            : Rectangle{muzzleStart.x - 12.0f, muzzleStart.y - 12.0f, 24.0f, 24.0f};
        triggerHitFlash(bounds);
        if (hpDamage > 0) {
            addFloatingText(std::to_string(hpDamage),
                {bounds.x + bounds.width * 0.5f, bounds.y + 36.0f}, FloatingTextType::Damage);
        } else {
            addFloatingText(u8"格擋", {bounds.x + bounds.width * 0.5f, bounds.y + 36.0f},
                            FloatingTextType::Block);
        }
        triggerMuzzleFlash(muzzleStart,
            {bounds.x + bounds.width * 0.5f, bounds.y + bounds.height * 0.5f});
    }
    if (hit) triggerScreenShake(5.0f, 0.16f);
}

bool HasNewCritical(const std::vector<std::string>& before,
                    const std::vector<std::string>& after) {
    const auto countCriticals = [](const std::vector<std::string>& log) {
        return std::count_if(log.begin(), log.end(), [](const std::string& line) {
            return line.find(u8"暴擊") != std::string::npos;
        });
    };
    return countCriticals(after) > countCriticals(before);
}

void TriggerPlayerFeedback(int oldHp, int oldArmor, const PlayerState& player,
                           Rectangle playerPanel) {
    const int hpDamage = std::max(0, oldHp - player.hp);
    const int armorDamage = std::max(0, oldArmor - player.armor);
    if (armorDamage > 0) {
        Sound::play(SoundEvent::ArmorHit);
        triggerHitFlash(playerPanel);
        addFloatingText(u8"護甲 -" + std::to_string(armorDamage),
                        {playerPanel.x + playerPanel.width * 0.5f, playerPanel.y + 44.0f},
                        FloatingTextType::Block);
    }
    if (hpDamage > 0) {
        triggerHitFlash(playerPanel);
        addFloatingText(u8"-" + std::to_string(hpDamage),
                        {playerPanel.x + playerPanel.width * 0.5f, playerPanel.y + 44.0f},
                        FloatingTextType::Damage);
    }
    if (hpDamage > 0 || armorDamage > 0) triggerScreenShake(7.0f, 0.2f);
}

} // namespace

CombatViewResult CombatView::Draw(GameState& state, CombatEngine& engine, Rng& rng) {
    CombatState& combat = state.combat;
    const float screenWidth = static_cast<float>(GetScreenWidth());
    const float margin = 24.0f;
    const float gap = 14.0f;
    const Rectangle toolbar{margin, 92.0f, screenWidth - margin * 2.0f, 30.0f};
    const Rectangle enemyRow{margin, 132.0f, screenWidth - margin * 2.0f, 164.0f};
    const Rectangle playerPanel{margin, 306.0f, 372.0f, 190.0f};
    const Rectangle logPanel{playerPanel.x + playerPanel.width + gap, 306.0f,
                             screenWidth - margin * 2.0f - playerPanel.width - gap, 190.0f};
    const Rectangle actionPanel{screenWidth - margin - 284.0f, 506.0f, 284.0f, 190.0f};
    const Rectangle handArea{margin, 506.0f, actionPanel.x - gap - margin, 190.0f};

    const std::size_t enemyCount = combat.enemies.size();
    const std::size_t handSize = combat.pile.hand.size();
    const bool playerTurn = combat.phase == CombatPhase::PlayerTurn &&
                            !CombatEngine::IsOver(combat) && viewedPile_ == 0;
    if (combat.selectedHandIndex >= static_cast<int>(handSize)) {
        combat.selectedHandIndex = -1;
        targetingMode_ = false;
        lastCardClickIndex_ = -1;
    }

    std::vector<Rectangle> enemyRects;
    enemyRects.reserve(enemyCount);
    if (enemyCount > 0) {
        const float slotWidth = std::min(297.0f,
            (enemyRow.width - gap * static_cast<float>(enemyCount - 1U)) /
                static_cast<float>(enemyCount));
        const float totalWidth = enemyCount * slotWidth + (enemyCount - 1U) * gap;
        const float startX = (screenWidth - totalWidth) * 0.5f;
        for (std::size_t i = 0; i < enemyCount; ++i) {
            enemyRects.push_back({startX + static_cast<float>(i) * (slotWidth + gap),
                                  enemyRow.y, slotWidth, enemyRow.height});
        }
    }

    std::vector<Rectangle> cardRects;
    cardRects.reserve(handSize);
    float cardWidth = 0.0f;
    float cardGap = 0.0f;
    float contentWidth = 0.0f;
    if (handSize > 0) {
        cardGap = handSize > 1U ? std::min(12.0f,
            std::max(0.0f, (handArea.width - static_cast<float>(handSize) * 64.0f) /
                               static_cast<float>(handSize - 1U))) : 0.0f;
        cardWidth = std::max(64.0f, std::min(196.0f,
            (handArea.width - cardGap * static_cast<float>(handSize - 1U)) /
                static_cast<float>(handSize)));
        contentWidth = static_cast<float>(handSize) * cardWidth +
                       static_cast<float>(handSize - 1U) * cardGap;
    }
    const float maxHandScroll = std::max(0.0f, contentWidth - handArea.width);
    cardLift_.resize(handSize, 0.0f);
    if (HitboxHovered(handArea)) handScrollOffset_ -= GetMouseWheelMove() * 64.0f;
    handScrollOffset_ = std::clamp(handScrollOffset_, 0.0f, maxHandScroll);
    for (std::size_t i = 0; i < handSize; ++i) {
        const float x = handArea.x + static_cast<float>(i) * (cardWidth + cardGap) - handScrollOffset_;
        cardRects.push_back({x, handArea.y + 18.0f, cardWidth, 172.0f});
    }

    CardDef selectedCardDef{};
    const CardDef* selectedCard = nullptr;
    if (combat.selectedHandIndex >= 0 && combat.selectedHandIndex < static_cast<int>(handSize)) {
        const CardInstance& instance = combat.pile.hand[static_cast<std::size_t>(combat.selectedHandIndex)];
        if (const CardDef* base = GetCardDef(instance.cardId)) {
            selectedCardDef = GetEffectiveCardDef(*base, instance.upgraded);
            selectedCard = &selectedCardDef;
        }
    }
    const bool needsConfirm = playerTurn && selectedCard != nullptr &&
                              selectedCard->target != TargetType::SingleEnemy;
    const Rectangle endTurnButton{actionPanel.x + 14.0f, actionPanel.y + 58.0f, 122.0f, 34.0f};
    const Rectangle reloadButton{actionPanel.x + 148.0f, actionPanel.y + 58.0f, 122.0f, 34.0f};
    const Rectangle confirmButton{actionPanel.x + 14.0f, actionPanel.y + 99.0f,
                                  actionPanel.width - 28.0f, 30.0f};
    const Rectangle drawPileButton{toolbar.x + toolbar.width - 236.0f, toolbar.y + 2.0f,
                                   108.0f, 26.0f};
    const Rectangle discardPileButton{toolbar.x + toolbar.width - 118.0f, toolbar.y + 2.0f,
                                      108.0f, 26.0f};

    const Vector2 muzzleStart{playerPanel.x + playerPanel.width * 0.5f,
                              playerPanel.y + playerPanel.height * 0.5f};

    const auto playCardWithFeedback = [&](std::size_t handIndex, std::size_t targetIndex) {
        if (handIndex >= combat.pile.hand.size()) return;
        const CardInstance instance = combat.pile.hand[handIndex];
        const CardDef* definition = GetCardDef(instance.cardId);
        const CardDef card = definition != nullptr
            ? GetEffectiveCardDef(*definition, instance.upgraded) : CardDef{};
        const std::vector<EnemyInstance> before = combat.enemies;
        const std::vector<std::string> oldLog = combat.battleLog;
        const int oldHp = state.player.hp;
        const int oldArmor = state.player.armor;
        const bool canDraw = !combat.pile.drawPile.empty() || !combat.pile.discardPile.empty();
        const CombatActionResult result = engine.PlayCard(state, handIndex, targetIndex, rng);
        if (result == CombatActionResult::Invalid) return;
        targetingMode_ = false;
        lastCardClickIndex_ = -1;
        lastCardClickTime_ = -1.0;

        Sound::play(SoundEvent::CardPlay);
        if (definition != nullptr && card.damage > 0 && card.ammoCost > 0) {
            if (const WeaponDef* weapon = GetWeaponDef(state.player.weaponId)) {
                Sound::play(weapon->shotSound);
            }
        }
        if (instance.cardId == "frag_grenade" || instance.cardId == "breaching_charge") {
            Sound::play(SoundEvent::Explosion);
        } else if (instance.cardId == "flashbang") {
            Sound::play(SoundEvent::Flashbang);
        }
        if (card.drawCards > 0 && canDraw) Sound::play(SoundEvent::CardDraw);
        TriggerEnemyFeedback(before, combat.enemies, enemyRects, muzzleStart);
        TriggerPlayerFeedback(oldHp, oldArmor, state.player, playerPanel);
        if (HasNewCritical(oldLog, combat.battleLog) && !enemyRects.empty()) {
            const std::size_t index = std::min(targetIndex, enemyRects.size() - 1U);
            addFloatingText(u8"暴擊！", {enemyRects[index].x + enemyRects[index].width * 0.5f,
                enemyRects[index].y + 36.0f}, FloatingTextType::Critical);
        }
    };

    const auto quickShotWithFeedback = [&](std::size_t targetIndex) {
        const std::vector<EnemyInstance> before = combat.enemies;
        const std::vector<std::string> oldLog = combat.battleLog;
        const int oldHp = state.player.hp;
        const int oldArmor = state.player.armor;
        const CombatActionResult result = engine.QuickShot(state, targetIndex, rng);
        if (result == CombatActionResult::Invalid) return;
        if (const WeaponDef* weapon = GetWeaponDef(state.player.weaponId)) {
            Sound::play(weapon->shotSound);
        }
        TriggerEnemyFeedback(before, combat.enemies, enemyRects, muzzleStart);
        TriggerPlayerFeedback(oldHp, oldArmor, state.player, playerPanel);
        if (targetIndex < enemyRects.size() && HasNewCritical(oldLog, combat.battleLog)) {
            const Rectangle& bounds = enemyRects[targetIndex];
            addFloatingText(u8"暴擊！", {bounds.x + bounds.width * 0.5f, bounds.y + 36.0f},
                            FloatingTextType::Critical);
        }
    };

    bool inputHandled = false;
    if (viewedPile_ != 0) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) viewedPile_ = 0;
    } else {
        if (HitboxClicked(drawPileButton)) {
            viewedPile_ = 1;
            inputHandled = true;
        } else if (HitboxClicked(discardPileButton)) {
            viewedPile_ = 2;
            inputHandled = true;
        }
        if (playerTurn && HitboxInputEnabled()) {
            if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
                combat.selectedHandIndex = -1;
                targetingMode_ = false;
                lastCardClickIndex_ = -1;
                lastCardClickTime_ = -1.0;
                inputHandled = true;
            }
            if (!inputHandled && HitboxContains(handArea, HitboxMousePosition())) {
                for (std::size_t i = 0; i < handSize; ++i) {
                    if (!HitboxClicked(cardRects[i])) continue;
                    const double now = GetTime();
                    const bool doubleClick = lastCardClickIndex_ == static_cast<int>(i) &&
                        lastCardClickTime_ >= 0.0 && now - lastCardClickTime_ <= 0.34;
                    const CardInstance instance = combat.pile.hand[i];
                    const CardDef* definition = GetCardDef(instance.cardId);
                    const CardDef card = definition != nullptr
                        ? GetEffectiveCardDef(*definition, instance.upgraded) : CardDef{};

                    if (doubleClick) {
                        lastCardClickIndex_ = -1;
                        lastCardClickTime_ = -1.0;
                        if (combat.selectedHandIndex != static_cast<int>(i)) engine.SelectCard(state, i);
                        if (card.apCost <= combat.ap && card.ammoCost <= state.player.ammo) {
                            if (card.target == TargetType::SingleEnemy) {
                                targetingMode_ = true;
                                Sound::play(SoundEvent::UiClick);
                            } else {
                                playCardWithFeedback(i, 0U);
                            }
                        } else {
                            targetingMode_ = false;
                            Sound::play(SoundEvent::Error);
                        }
                    } else {
                        if (engine.SelectCard(state, i)) Sound::play(SoundEvent::UiClick);
                        targetingMode_ = false;
                        lastCardClickIndex_ = static_cast<int>(i);
                        lastCardClickTime_ = now;
                    }
                    inputHandled = true;
                    break;
                }
            }
            if (!inputHandled) {
                for (std::size_t i = 0; i < enemyCount; ++i) {
                    if (!HitboxClicked(enemyRects[i])) continue;
                    if (combat.selectedHandIndex >= 0) {
                        const CardInstance& selectedInstance = combat.pile.hand[
                            static_cast<std::size_t>(combat.selectedHandIndex)];
                        const CardDef* selectedDefinition = GetCardDef(selectedInstance.cardId);
                        if (selectedDefinition != nullptr && selectedDefinition->target == TargetType::Self) {
                            // Self cards never consume an enemy click as an implicit target.
                            inputHandled = true;
                            break;
                        }
                        playCardWithFeedback(static_cast<std::size_t>(combat.selectedHandIndex), i);
                    } else {
                        quickShotWithFeedback(i);
                    }
                    inputHandled = true;
                    break;
                }
            }
            if (!inputHandled && HitboxClicked(endTurnButton)) {
                const std::vector<EnemyInstance> before = combat.enemies;
                const int oldHp = state.player.hp;
                const int oldArmor = state.player.armor;
                const CombatActionResult result = engine.EndTurn(state, rng);
                if (result != CombatActionResult::Invalid) {
                    if (result == CombatActionResult::TurnEnded) Sound::play(SoundEvent::CardDraw);
                    TriggerEnemyFeedback(before, combat.enemies, enemyRects, muzzleStart);
                    TriggerPlayerFeedback(oldHp, oldArmor, state.player, playerPanel);
                }
                inputHandled = true;
            }
            if (!inputHandled && HitboxClicked(reloadButton)) {
                if (engine.Reload(state) == CombatActionResult::Reloaded) {
                    Sound::play(SoundEvent::Reload);
                    addFloatingText(u8"換彈完成", {playerPanel.x + playerPanel.width * 0.5f,
                        playerPanel.y + 44.0f}, FloatingTextType::Block);
                }
                inputHandled = true;
            }
            if (!inputHandled && needsConfirm && HitboxClicked(confirmButton)) {
                playCardWithFeedback(static_cast<std::size_t>(combat.selectedHandIndex), 0);
                inputHandled = true;
            }
            if (!inputHandled) {
                const std::size_t consumableCount = std::min<std::size_t>(state.player.consumables.size(), 3U);
                const float buttonGap = 4.0f;
                const float buttonWidth = (actionPanel.width - 28.0f -
                    buttonGap * static_cast<float>(consumableCount > 0U ? consumableCount - 1U : 0U)) /
                    static_cast<float>(std::max<std::size_t>(1U, consumableCount));
                for (std::size_t i = 0; i < consumableCount; ++i) {
                    const Rectangle button{actionPanel.x + 14.0f +
                        static_cast<float>(i) * (buttonWidth + buttonGap), actionPanel.y + 143.0f,
                        buttonWidth, 34.0f};
                    if (!HitboxClicked(button)) continue;
                    const ConsumableDef* definition = i < state.player.consumables.size()
                        ? GetConsumableDef(state.player.consumables[i]) : nullptr;
                    const std::vector<EnemyInstance> before = combat.enemies;
                    const int oldHp = state.player.hp;
                    const int oldArmor = state.player.armor;
                    const CombatActionResult result = engine.UseConsumable(state, i);
                    if (result != CombatActionResult::Invalid) {
                        if (definition != nullptr && definition->effect == ConsumableEffect::DamageAllEnemies) {
                            Sound::play(SoundEvent::Explosion);
                        } else if (definition != nullptr && definition->effect == ConsumableEffect::StunAllEnemies) {
                            Sound::play(SoundEvent::Flashbang);
                            triggerScreenShake(3.0f, 0.14f);
                        } else {
                            Sound::play(SoundEvent::CardPlay);
                        }
                        TriggerEnemyFeedback(before, combat.enemies, enemyRects, muzzleStart);
                        TriggerPlayerFeedback(oldHp, oldArmor, state.player, playerPanel);
                    }
                    inputHandled = true;
                    break;
                }
            }
            if (!inputHandled && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
                combat.selectedHandIndex >= 0) {
                combat.selectedHandIndex = -1;
                targetingMode_ = false;
                lastCardClickIndex_ = -1;
                lastCardClickTime_ = -1.0;
            }
        }
    }

    DrawPanel(toolbar);
    DrawLabel(u8"AP", {toolbar.x + 12.0f, toolbar.y + 6.0f}, 14.0f, Theme::Amber);
    for (int i = 0; i < combat.maxAp; ++i) {
        const float centerX = toolbar.x + 54.0f + static_cast<float>(i) * 22.0f;
        const float centerY = toolbar.y + 15.0f;
        DrawCircleV({centerX, centerY}, 6.0f, i < combat.ap ? Theme::Amber : Theme::PanelRaised);
        DrawCircleLines(static_cast<int>(centerX), static_cast<int>(centerY), 6.0f, Theme::Border);
    }
    DrawButton(drawPileButton, TextFormat("抽牌堆 %d", static_cast<int>(combat.pile.drawPile.size())));
    DrawButton(discardPileButton, TextFormat("棄牌堆 %d", static_cast<int>(combat.pile.discardPile.size())));
    if (playerTurn && selectedCard != nullptr) {
        const std::string hint = targetingMode_ ? u8"目標模式：點擊要攻擊的敵人"
            : (selectedCard->target == TargetType::SingleEnemy
                ? u8"雙擊卡牌進入目標模式，或直接點擊敵人"
                : (selectedCard->target == TargetType::Self
                    ? u8"雙擊卡牌即可對自己施放" : u8"雙擊卡牌即可對全體施放"));
        DrawLabel(hint, {toolbar.x + 178.0f, toolbar.y + 7.0f}, 11.0f,
                  targetingMode_ ? Theme::Amber : Theme::MutedText);
    }

    for (std::size_t i = 0; i < enemyCount; ++i) {
        DrawEnemySlot(enemyRects[i], combat.enemies[i], HitboxHovered(enemyRects[i]));
    }
    DrawPlayerPanel(playerPanel, state);
    DrawBattleLog(logPanel, combat);

    BeginScissorMode(static_cast<int>(handArea.x), static_cast<int>(handArea.y),
                     static_cast<int>(handArea.width), static_cast<int>(handArea.height));
    for (std::size_t i = 0; i < handSize; ++i) {
        const CardInstance& instance = combat.pile.hand[i];
        const CardDef* base = GetCardDef(instance.cardId);
        if (base == nullptr) continue;
        const CardDef card = GetEffectiveCardDef(*base, instance.upgraded);
        const bool playable = playerTurn && card.apCost <= combat.ap && card.ammoCost <= state.player.ammo;
        const bool hovered = HitboxHovered(cardRects[i]) && HitboxContains(handArea, HitboxMousePosition());
        const float animation = EaseOutCubic(std::clamp(GetFrameTime() * 10.0f, 0.0f, 1.0f));
        cardLift_[i] = Lerp(cardLift_[i], hovered ? 10.0f : 0.0f, animation);
        Rectangle drawBounds = cardRects[i];
        drawBounds.y -= cardLift_[i];
        DrawHandCard(drawBounds, card, combat.selectedHandIndex == static_cast<int>(i), playable,
                     targetingMode_ && combat.selectedHandIndex == static_cast<int>(i));
    }
    EndScissorMode();
    if (handSize == 0) {
        DrawLabel(u8"手牌已空——結束回合以抽取新卡。",
                  {handArea.x + 24.0f, handArea.y + handArea.height * 0.5f - 9.0f},
                  15.0f, Theme::MutedText);
    }

    DrawPanel(actionPanel);
    DrawLabel(u8"回合 " + std::to_string(combat.turnNumber) + u8"  |  敵方 " +
                  std::to_string(CombatEngine::LivingEnemyCount(combat)),
              {actionPanel.x + 14.0f, actionPanel.y + 12.0f}, 14.0f, Theme::Text);
    DrawButton(endTurnButton, u8"結束回合", playerTurn);
    const int ammoCapacity = std::max(0, AmmoCapacity(state.player));
    DrawButton(reloadButton, u8"快速換彈 1 AP",
               playerTurn && combat.ap > 0 && state.player.ammo < ammoCapacity);
    if (needsConfirm) {
        DrawButton(confirmButton,
            selectedCard->target == TargetType::Self ? u8"施放於自己" : u8"施放於全體敵人",
            true);
    }

    const std::size_t consumableCount = std::min<std::size_t>(state.player.consumables.size(), 3U);
    const float buttonGap = 4.0f;
    const float buttonWidth = (actionPanel.width - 28.0f -
        buttonGap * static_cast<float>(consumableCount > 0U ? consumableCount - 1U : 0U)) /
        static_cast<float>(std::max<std::size_t>(1U, consumableCount));
    for (std::size_t i = 0; i < consumableCount; ++i) {
        const Rectangle button{actionPanel.x + 14.0f + static_cast<float>(i) *
            (buttonWidth + buttonGap), actionPanel.y + 143.0f, buttonWidth, 34.0f};
        const ConsumableDef* definition = GetConsumableDef(state.player.consumables[i]);
        const char* label = definition == nullptr ? "??" :
            (definition->effect == ConsumableEffect::Heal ? u8"醫療" :
             definition->effect == ConsumableEffect::RestoreArmor ? u8"插板" :
             definition->effect == ConsumableEffect::DamageAllEnemies ? u8"手榴彈" : u8"閃光");
        DrawButton(button, label, playerTurn && definition != nullptr);
    }
    if (consumableCount == 0U) {
        DrawLabel(u8"尚無戰術消耗品", {actionPanel.x + 14.0f, actionPanel.y + 151.0f},
                  13.0f, Theme::MutedText);
    }

    if (viewedPile_ != 0) {
        bool close = false;
        DrawPileOverlay(viewedPile_, combat, close);
        if (close) viewedPile_ = 0;
    }
    if (CombatEngine::IsOver(combat)) {
        return combat.phase == CombatPhase::Victory ? CombatViewResult::Victory
                                                    : CombatViewResult::Defeat;
    }
    return CombatViewResult::None;
}

} // namespace pz
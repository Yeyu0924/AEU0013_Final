#include "engine/CombatEngine.hpp"

#include "data/GameData.hpp"
#include "engine/DagMap.hpp"
#include "engine/DeckEngine.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace pz {
namespace {

constexpr int kBaseOpeningHand = 5;
constexpr int kCardsPerTurn = 5;
constexpr int kMaxEnemies = 4;
constexpr std::size_t kMaxLogEntries = 60;

int SumPerkMagnitude(const PlayerState& player, PerkEffect effect) {
    int total = 0;
    for (const std::string& id : player.perkIds) {
        const PerkDef* perk = GetPerkDef(id);
        if (perk != nullptr && perk->effect == effect) total += perk->magnitude;
    }
    return total;
}

bool HasPerk(const PlayerState& player, const std::string& perkId) {
    return std::find(player.perkIds.begin(), player.perkIds.end(), perkId) != player.perkIds.end();
}

// MaxHp/MaxArmor/MaxAmmo perks are already baked into player stats when acquired
// (see Modals::ApplyPerk), so only dynamic bonuses are summed here.
int WeaponBonusDamage(const PlayerState& player) {
    int bonus = SumPerkMagnitude(player, PerkEffect::BonusDamage);
    const WeaponDef* weapon = GetWeaponDef(player.weaponId);
    if (weapon != nullptr) bonus += weapon->bonusDamage;
    return bonus;
}

float CritChanceFor(const PlayerState& player) {
    float chance = 0.0f;
    const WeaponDef* weapon = GetWeaponDef(player.weaponId);
    if (weapon != nullptr) chance += weapon->critChance;
    for (const std::string& id : player.accessoryIds) {
        const AccessoryDef* accessory = GetAccessoryDef(id);
        if (accessory != nullptr) chance += accessory->critBonus;
    }
    chance += static_cast<float>(SumPerkMagnitude(player, PerkEffect::CritChance)) / 100.0f;
    return std::clamp(chance, 0.0f, 1.0f);
}

int AmmoCapacity(const PlayerState& player) {
    int capacity = player.maxAmmo;
    for (const std::string& id : player.accessoryIds) {
        const AccessoryDef* accessory = GetAccessoryDef(id);
        if (accessory != nullptr) capacity += accessory->ammoBonus;
    }
    return std::max(0, capacity);
}

StatusEffect* FindStatus(std::vector<StatusEffect>& statuses, StatusType type) {
    for (StatusEffect& status : statuses) {
        if (status.type == type) return &status;
    }
    return nullptr;
}

bool HasStatus(const std::vector<StatusEffect>& statuses, StatusType type) {
    return FindStatus(const_cast<std::vector<StatusEffect>&>(statuses), type) != nullptr;
}

void AddStatus(std::vector<StatusEffect>& statuses, StatusType type, int stacks, int duration) {
    if (stacks <= 0 || duration <= 0) return;
    if (StatusEffect* existing = FindStatus(statuses, type)) {
        existing->stacks += stacks;
        existing->duration = std::max(existing->duration, duration);
        return;
    }
    statuses.push_back({type, stacks, duration});
}

void TickStatuses(std::vector<StatusEffect>& statuses) {
    for (StatusEffect& status : statuses) --status.duration;
    statuses.erase(std::remove_if(statuses.begin(), statuses.end(),
                                  [](const StatusEffect& s) { return s.duration <= 0; }),
                   statuses.end());
}

void AddLog(CombatState& combat, const std::string& line) {
    combat.battleLog.push_back(line);
    if (combat.battleLog.size() > kMaxLogEntries) {
        combat.battleLog.erase(combat.battleLog.begin(),
                               combat.battleLog.end() - static_cast<std::ptrdiff_t>(kMaxLogEntries));
    }
}

bool IsAlive(const EnemyInstance& enemy) { return enemy.hp > 0; }

EnemyInstance MakeEnemy(const std::string& defId) {
    const EnemyDef* def = GetEnemyDef(defId);
    if (def == nullptr) throw std::logic_error("combat references missing enemy def: " + defId);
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

// Returns the damage actually dealt to HP after armor absorption.
int DealDamageToEnemy(EnemyInstance& enemy, int damage, bool ignoreArmor) {
    if (!ignoreArmor && enemy.armor > 0 && damage > 0) {
        const int absorbed = std::min(enemy.armor, damage);
        enemy.armor -= absorbed;
        damage -= absorbed;
    }
    const int dealt = std::max(0, damage);
    enemy.hp = std::max(0, enemy.hp - dealt);
    return dealt;
}

// Returns the damage actually dealt to player HP. Evade stacks negate a whole attack.
int DealDamageToPlayer(GameState& state, int damage) {
    if (damage <= 0) return 0;
    if (StatusEffect* evade = FindStatus(state.combat.playerStatuses, StatusType::Evade)) {
        if (evade->stacks > 0) {
            --evade->stacks;
            if (evade->stacks <= 0) evade->duration = 0;
            return 0;
        }
    }
    if (state.player.armor > 0) {
        const int absorbed = std::min(state.player.armor, damage);
        state.player.armor -= absorbed;
        damage -= absorbed;
    }
    state.player.hp -= damage;
    return std::max(0, damage);
}

// Reduces incoming enemy damage from player-side defensive statuses.
int ReduceIncomingDamage(const std::vector<StatusEffect>& enemyStatuses, int damage) {
    if (HasStatus(enemyStatuses, StatusType::Blinded)) {
        damage = static_cast<int>(std::floor(damage * 0.75f));
    }
    if (HasStatus(enemyStatuses, StatusType::Suppressed)) {
        damage = static_cast<int>(std::floor(damage * 0.7f));
    }
    return std::max(0, damage);
}

void ScaleEnemyForDepth(EnemyInstance& enemy, int depth, int hpPerDepth,
                        bool boss) {
    enemy.maxHp += depth * hpPerDepth;
    enemy.hp = enemy.maxHp;
    enemy.armor += depth / 3;
    enemy.intentDamageBonus = depth / 2 + (depth > 0 && boss ? 1 : 0);
}

void ApplyIntentScaling(EnemyInstance& enemy) {
    if (enemy.intentDamageBonus <= 0) return;
    switch (enemy.currentIntent.type) {
        case IntentType::Attack:
        case IntentType::HeavyCharge:
            enemy.currentIntent.value += enemy.intentDamageBonus;
            break;
        case IntentType::Defend:
        case IntentType::Heal:
            enemy.currentIntent.value += enemy.intentDamageBonus / 2;
            break;
        case IntentType::Debuff:
        case IntentType::Summon:
            break;
    }
}

void AdvancePattern(EnemyInstance& enemy) {
    const EnemyDef* def = GetEnemyDef(enemy.defId);
    if (def == nullptr || def->pattern.empty()) return;
    enemy.patternIndex = (enemy.patternIndex + 1) % static_cast<int>(def->pattern.size());
    enemy.currentIntent = def->pattern[static_cast<std::size_t>(enemy.patternIndex)];
    ApplyIntentScaling(enemy);
}

} // namespace

void CombatEngine::StartCombat(GameState& state, NodeType nodeType, Rng& rng) {
    CombatState& combat = state.combat;
    combat = CombatState{};
    combat.isBossBattle = nodeType == NodeType::Boss;
    combat.isEliteBattle = nodeType == NodeType::Elite;

    // Build the encounter.
    if (nodeType == NodeType::Boss) {
        combat.enemies.push_back(MakeEnemy("blackhawk_commander"));
    } else if (nodeType == NodeType::Elite) {
        const std::vector<std::string> pool = {"shield_bearer", "support_gunner", "jammer"};
        for (const std::string& id : rng.Sample(pool, 2)) combat.enemies.push_back(MakeEnemy(id));
    } else {
        const std::vector<std::string> pool = {"rifleman", "scout_sniper", "shield_bearer", "jammer",
                                               "support_gunner"};
        combat.enemies.push_back(MakeEnemy(rng.Choose(pool)));
        if (rng.Chance(0.45)) combat.enemies.push_back(MakeEnemy(rng.Choose(pool)));
    }

    int layer = 1;
    if (const MapNode* node = FindMapNode(state.map, state.map.currentNodeId)) {
        layer = node->layer;
    }
    const int depth = std::clamp(layer - 1, 0, 7);
    combat.depth = depth;
    for (EnemyInstance& enemy : combat.enemies) {
        const EnemyDef* definition = GetEnemyDef(enemy.defId);
        const bool isBoss = definition != nullptr && definition->isBoss;
        const int hpPerDepth = isBoss ? 5 : (nodeType == NodeType::Elite ? 4 : 3);
        ScaleEnemyForDepth(enemy, depth, hpPerDepth, isBoss);
        ApplyIntentScaling(enemy);
    }

    // Fresh deck, ammo and combat-start perks.
    InitializeDeck(combat.pile, state.player.masterDeck, rng);
    state.player.ammo = AmmoCapacity(state.player);
    const int startArmor = SumPerkMagnitude(state.player, PerkEffect::ArmorOnCombatStart);
    if (startArmor > 0) {
        state.player.armor = std::min(state.player.maxArmor, state.player.armor + startArmor);
    }

    combat.ap = combat.maxAp;
    combat.turnNumber = 1;
    combat.phase = CombatPhase::PlayerTurn;
    DrawCards(combat.pile, OpeningHandSize(state), rng);
    state.stats.pendingEliteDrawBonus = 0;

    std::string names;
    for (const EnemyInstance& enemy : combat.enemies) {
        if (!names.empty()) names += u8"、";
        names += enemy.name;
    }
    if (combat.isBossBattle) AddLog(combat, u8"首領戰開始！");
    else if (combat.isEliteBattle) AddLog(combat, u8"菁英戰開始！");
    AddLog(combat, u8"遭遇敵軍：" + names);
}

bool CombatEngine::SelectCard(GameState& state, std::size_t handIndex) {
    CombatState& combat = state.combat;
    if (combat.phase != CombatPhase::PlayerTurn) return false;
    if (handIndex >= combat.pile.hand.size()) return false;
    combat.selectedHandIndex =
        combat.selectedHandIndex == static_cast<int>(handIndex) ? -1 : static_cast<int>(handIndex);
    return true;
}

CombatActionResult CombatEngine::PlayCard(GameState& state, std::size_t handIndex,
                                          std::size_t targetIndex, Rng& rng) {
    CombatState& combat = state.combat;
    if (combat.phase != CombatPhase::PlayerTurn) return CombatActionResult::Invalid;
    if (handIndex >= combat.pile.hand.size()) return CombatActionResult::Invalid;

    const CardInstance& instance = combat.pile.hand[handIndex];
    const CardDef* base = GetCardDef(instance.cardId);
    if (base == nullptr) return CombatActionResult::Invalid;
    const CardDef card = GetEffectiveCardDef(*base, instance.upgraded);

    if (card.apCost > combat.ap) {
        AddLog(combat, u8"AP 不足，無法打出「" + card.name + u8"」。");
        return CombatActionResult::Invalid;
    }
    if (card.ammoCost > state.player.ammo) {
        AddLog(combat, u8"彈藥不足，無法打出「" + card.name + u8"」。");
        return CombatActionResult::Invalid;
    }
    if (card.target == TargetType::SingleEnemy &&
        (targetIndex >= combat.enemies.size() || !IsAlive(combat.enemies[targetIndex]))) {
        return CombatActionResult::Invalid;
    }

    combat.ap -= card.apCost;
    state.player.ammo -= card.ammoCost;
    combat.selectedHandIndex = -1;

    // Damage hits.
    if (card.damage > 0 && card.target != TargetType::Self) {
        const int weaponBonus = WeaponBonusDamage(state.player);
        const float critChance = CritChanceFor(state.player);
        int totalDealt = 0;
        std::string targetName;
        for (int hit = 0; hit < std::max(1, card.hits); ++hit) {
            for (std::size_t index = 0; index < combat.enemies.size(); ++index) {
                EnemyInstance& enemy = combat.enemies[index];
                if (!IsAlive(enemy)) continue;
                if (card.target == TargetType::SingleEnemy && index != targetIndex) continue;

                int damage = card.damage + weaponBonus;
                if (HasStatus(combat.playerStatuses, StatusType::Suppressed)) {
                    damage = static_cast<int>(std::floor(damage * 0.7f));
                }
                if (HasStatus(enemy.statuses, StatusType::ArmorBreak)) {
                    damage = static_cast<int>(std::floor(damage * 1.35f));
                }
                const bool crit = card.guaranteedCrit || rng.Chance(critChance);
                if (crit) damage = static_cast<int>(std::floor(damage * 1.5f));

                const int dealt = DealDamageToEnemy(enemy, damage, card.ignoreArmor);
                totalDealt += dealt;
                targetName = enemy.name;
                if (crit) AddLog(combat, u8"暴擊！");
                if (enemy.hp <= 0) AddLog(combat, enemy.name + u8" 被擊斃。");
            }
        }
        AddLog(combat, u8"「" + card.name + u8"」對 " + targetName + u8" 造成 " +
                           std::to_string(totalDealt) + u8" 點傷害。");
    }

    // Statuses applied by the card.
    if (card.statusDuration > 0 && card.statusStacks > 0) {
        if (card.target == TargetType::SingleEnemy) {
            AddStatus(combat.enemies[targetIndex].statuses, card.applyStatus, card.statusStacks,
                      card.statusDuration);
        } else if (card.target == TargetType::AllEnemies) {
            for (EnemyInstance& enemy : combat.enemies) {
                if (IsAlive(enemy)) {
                    AddStatus(enemy.statuses, card.applyStatus, card.statusStacks, card.statusDuration);
                }
            }
        } else {
            AddStatus(combat.playerStatuses, card.applyStatus, card.statusStacks, card.statusDuration);
        }
    }

    if (card.armorGain > 0) {
        state.player.armor = std::min(state.player.maxArmor, state.player.armor + card.armorGain);
    }
    if (card.healing > 0) {
        const int healing = card.healing + SumPerkMagnitude(state.player, PerkEffect::HealingBonus);
        state.player.hp = std::min(state.player.maxHp, state.player.hp + healing);
    }
    if (card.apGain > 0) combat.ap = std::min(combat.maxAp, combat.ap + card.apGain);
    if (card.reloadFull) state.player.ammo = AmmoCapacity(state.player);
    if (card.drawCards > 0) DrawCards(combat.pile, card.drawCards, rng);

    if (card.exhaust) MoveCardToExhaust(combat.pile, handIndex);
    else MoveCardToDiscard(combat.pile, handIndex);

    AddLog(combat, u8"打出「" + card.name + u8"」。");
    if (LivingEnemyCount(combat) == 0) {
        combat.phase = CombatPhase::Victory;
        AddLog(combat, u8"戰鬥勝利！");
        return CombatActionResult::Victory;
    }
    return CombatActionResult::CardPlayed;
}

CombatActionResult CombatEngine::QuickShot(GameState& state, std::size_t targetIndex, Rng& rng) {
    CombatState& combat = state.combat;
    if (combat.phase != CombatPhase::PlayerTurn) return CombatActionResult::Invalid;
    if (targetIndex >= combat.enemies.size() || !IsAlive(combat.enemies[targetIndex])) {
        return CombatActionResult::Invalid;
    }
    if (combat.ap < 1) {
        AddLog(combat, u8"AP 不足，無法快速射擊。");
        return CombatActionResult::Invalid;
    }
    if (state.player.ammo <= 0) {
        AddLog(combat, u8"彈藥耗盡，無法快速射擊。");
        return CombatActionResult::Invalid;
    }

    --combat.ap;
    --state.player.ammo;
    EnemyInstance& enemy = combat.enemies[targetIndex];
    int damage = 2 + WeaponBonusDamage(state.player);
    if (HasStatus(combat.playerStatuses, StatusType::Suppressed)) {
        damage = static_cast<int>(std::floor(damage * 0.7f));
    }
    if (HasStatus(enemy.statuses, StatusType::ArmorBreak)) {
        damage = static_cast<int>(std::floor(damage * 1.35f));
    }
    const bool crit = rng.Chance(CritChanceFor(state.player));
    if (crit) damage = static_cast<int>(std::floor(damage * 1.5f));
    const int dealt = DealDamageToEnemy(enemy, damage, false);
    if (crit) AddLog(combat, u8"快速射擊暴擊！");
    AddLog(combat, u8"快速射擊對 " + enemy.name + u8" 造成 " + std::to_string(dealt) + u8" 點傷害。");
    if (enemy.hp <= 0) AddLog(combat, enemy.name + u8" 被擊斃。");

    if (LivingEnemyCount(combat) == 0) {
        combat.phase = CombatPhase::Victory;
        AddLog(combat, u8"戰鬥勝利！");
        return CombatActionResult::Victory;
    }
    return CombatActionResult::QuickShot;
}

CombatActionResult CombatEngine::Reload(GameState& state) {
    CombatState& combat = state.combat;
    if (combat.phase != CombatPhase::PlayerTurn) return CombatActionResult::Invalid;
    if (combat.ap < 1) {
        AddLog(combat, u8"AP 不足，無法快速換彈。");
        return CombatActionResult::Invalid;
    }
    const int capacity = AmmoCapacity(state.player);
    if (state.player.ammo >= capacity) {
        AddLog(combat, u8"彈匣已滿，無需換彈。");
        return CombatActionResult::Invalid;
    }
    --combat.ap;
    state.player.ammo = capacity;
    AddLog(combat, u8"快速換彈完成，彈匣已填滿。");
    return CombatActionResult::Reloaded;
}

CombatActionResult CombatEngine::UseConsumable(GameState& state, std::size_t inventoryIndex) {
    CombatState& combat = state.combat;
    if (combat.phase != CombatPhase::PlayerTurn || inventoryIndex >= state.player.consumables.size()) {
        return CombatActionResult::Invalid;
    }
    const ConsumableDef* definition = GetConsumableDef(state.player.consumables[inventoryIndex]);
    if (definition == nullptr) {
        AddLog(combat, u8"無法使用未知的戰術消耗品。");
        return CombatActionResult::Invalid;
    }

    switch (definition->effect) {
        case ConsumableEffect::Heal:
            state.player.hp = static_cast<int>(std::min<long long>(state.player.maxHp,
                static_cast<long long>(state.player.hp) + std::max(0, definition->magnitude)));
            break;
        case ConsumableEffect::RestoreArmor:
            state.player.armor = static_cast<int>(std::min<long long>(state.player.maxArmor,
                static_cast<long long>(state.player.armor) + std::max(0, definition->magnitude)));
            break;
        case ConsumableEffect::DamageAllEnemies:
            for (EnemyInstance& enemy : combat.enemies) {
                if (!IsAlive(enemy)) continue;
                const int dealt = DealDamageToEnemy(enemy, std::max(0, definition->magnitude), false);
                AddLog(combat, definition->name + u8"對 " + enemy.name + u8" 造成 " +
                    std::to_string(dealt) + u8" 點傷害。");
                if (!IsAlive(enemy)) AddLog(combat, enemy.name + u8" 被擊斃。");
            }
            break;
        case ConsumableEffect::StunAllEnemies:
            for (EnemyInstance& enemy : combat.enemies) {
                if (!IsAlive(enemy)) continue;
                AddStatus(enemy.statuses, StatusType::Blinded, 1, 1);
                enemy.isCharging = false;
            }
            break;
    }

    const std::string name = definition->name;
    state.player.consumables.erase(state.player.consumables.begin() +
                                   static_cast<std::ptrdiff_t>(inventoryIndex));
    AddLog(combat, u8"使用戰術消耗品「" + name + u8"」。");
    if (LivingEnemyCount(combat) == 0) {
        combat.phase = CombatPhase::Victory;
        AddLog(combat, u8"戰鬥勝利！");
        return CombatActionResult::Victory;
    }
    return CombatActionResult::ConsumableUsed;
}

CombatActionResult CombatEngine::EndTurn(GameState& state, Rng& rng) {
    (void)rng;
    CombatState& combat = state.combat;
    if (combat.phase != CombatPhase::PlayerTurn) return CombatActionResult::Invalid;

    // Discard the whole hand.
    while (!combat.pile.hand.empty()) MoveCardToDiscard(combat.pile, 0);
    combat.selectedHandIndex = -1;
    combat.phase = CombatPhase::EnemyTurn;
    ++state.stats.turnsTaken;

    // Resolve each enemy's current intent (summons act starting next round).
    combat.enemies.reserve(kMaxEnemies);
    const std::size_t actingCount = combat.enemies.size();
    for (std::size_t index = 0; index < actingCount; ++index) {
        EnemyInstance& enemy = combat.enemies[index];
        if (!IsAlive(enemy)) continue;
        const EnemyIntent& intent = enemy.currentIntent;

        if (HasStatus(enemy.statuses, StatusType::Blinded)) {
            AddLog(combat, enemy.name + u8" 遭致盲，跳過本回合行動。");
            enemy.isCharging = false;
            AdvancePattern(enemy);
        } else if (enemy.isCharging) {
            const int damage = ReduceIncomingDamage(enemy.statuses, intent.value);
            const int dealt = DealDamageToPlayer(state, damage);
            AddLog(combat, enemy.name + u8" 放出蓄力攻擊，對你造成 " + std::to_string(dealt) + u8" 點傷害。");
            enemy.isCharging = false;
            AdvancePattern(enemy);
        } else {
            switch (intent.type) {
                case IntentType::Attack: {
                    const int damage = ReduceIncomingDamage(enemy.statuses, intent.value);
                    const int dealt = DealDamageToPlayer(state, damage);
                    AddLog(combat, enemy.name + u8" 使用「" + intent.label + u8"」，對你造成 " +
                                       std::to_string(dealt) + u8" 點傷害。");
                    AdvancePattern(enemy);
                    break;
                }
                case IntentType::HeavyCharge: {
                    if (HasStatus(enemy.statuses, StatusType::Blinded)) {
                        AddLog(combat, enemy.name + u8" 的蓄力被致盲打斷！");
                        AdvancePattern(enemy);
                    } else {
                        enemy.isCharging = true;
                        AddLog(combat, enemy.name + u8" 開始蓄力「" + intent.label + u8"」。");
                    }
                    break;
                }
                case IntentType::Defend: {
                    enemy.armor += intent.value;
                    AddLog(combat, enemy.name + u8" 使用「" + intent.label + u8"」，獲得 " +
                                       std::to_string(intent.value) + u8" 點護甲。");
                    AdvancePattern(enemy);
                    break;
                }
                case IntentType::Debuff: {
                    // Duration 2 so the debuff survives the end-of-round tick and still
                    // affects the player's next turn (duration 1 would expire immediately).
                    AddStatus(combat.playerStatuses, StatusType::Suppressed, intent.value, 2);
                    AddLog(combat, enemy.name + u8" 使用「" + intent.label + u8"」，你被壓制了。");
                    AdvancePattern(enemy);
                    break;
                }
                case IntentType::Heal: {
                    enemy.hp = std::min(enemy.maxHp, enemy.hp + intent.value);
                    AddLog(combat, enemy.name + u8" 使用「" + intent.label + u8"」，恢復 " +
                                       std::to_string(intent.value) + u8" 點生命。");
                    AdvancePattern(enemy);
                    break;
                }
                case IntentType::Summon: {
                    if (static_cast<int>(combat.enemies.size()) < kMaxEnemies) {
                        EnemyInstance reinforcement = MakeEnemy("rifleman");
                        ScaleEnemyForDepth(reinforcement, combat.depth, 3, false);
                        ApplyIntentScaling(reinforcement);
                        combat.enemies.push_back(std::move(reinforcement));
                        AddLog(combat, enemy.name + u8" 使用「" + intent.label + u8"」，召喚了一名步槍兵！");
                    } else {
                        AddLog(combat, enemy.name + u8" 試圖增援，但戰場已經滿員。");
                    }
                    AdvancePattern(enemy);
                    break;
                }
            }
        }

        if (state.player.hp <= 0) {
            state.player.hp = 0;
            combat.phase = CombatPhase::Defeat;
            AddLog(combat, u8"你倒下了……任務失敗。");
            return CombatActionResult::Defeat;
        }
    }

    // End-of-round status ticks: bleed damages enemies ignoring armor, then durations tick.
    for (EnemyInstance& enemy : combat.enemies) {
        if (!IsAlive(enemy)) continue;
        if (const StatusEffect* bleed = FindStatus(const_cast<std::vector<StatusEffect>&>(enemy.statuses),
                                                   StatusType::Bleed)) {
            if (bleed->stacks > 0) {
                enemy.hp -= bleed->stacks;
                AddLog(combat, enemy.name + u8" 因流血損失 " + std::to_string(bleed->stacks) + u8" 點生命。");
                if (enemy.hp <= 0) AddLog(combat, enemy.name + u8" 因流血倒下。");
            }
        }
    }
    for (EnemyInstance& enemy : combat.enemies) TickStatuses(enemy.statuses);
    TickStatuses(combat.playerStatuses);

    if (LivingEnemyCount(combat) == 0) {
        combat.phase = CombatPhase::Victory;
        AddLog(combat, u8"戰鬥勝利！");
        return CombatActionResult::Victory;
    }

    // Next player turn.
    ++combat.turnNumber;
    combat.phase = CombatPhase::PlayerTurn;
    combat.ap = combat.maxAp;
    DrawCards(combat.pile, kCardsPerTurn, rng);
    AddLog(combat, u8"—— 第 " + std::to_string(combat.turnNumber) + u8" 回合 ——");
    return CombatActionResult::TurnEnded;
}

/* static */ bool CombatEngine::IsOver(const CombatState& combat) {
    return combat.phase == CombatPhase::Victory || combat.phase == CombatPhase::Defeat;
}

/* static */ int CombatEngine::LivingEnemyCount(const CombatState& combat) {
    int count = 0;
    for (const EnemyInstance& enemy : combat.enemies) {
        if (IsAlive(enemy)) ++count;
    }
    return count;
}

std::size_t CombatEngine::OpeningHandSize(const GameState& state) const {
    std::size_t size = kBaseOpeningHand;
    size += static_cast<std::size_t>(SumPerkMagnitude(state.player, PerkEffect::FirstTurnDraw));
    for (const std::string& id : state.player.accessoryIds) {
        const AccessoryDef* accessory = GetAccessoryDef(id);
        if (accessory != nullptr) size += static_cast<std::size_t>(accessory->firstTurnDrawBonus);
    }
    size += static_cast<std::size_t>(std::max(0, state.stats.pendingEliteDrawBonus));
    return size;
}

void CombatEngine::GrantEliteWinDrawBonus(GameState& state) {
    if (!HasPerk(state.player, "elite_intelligence")) return;
    const long long bonus = static_cast<long long>(state.stats.pendingEliteDrawBonus) +
        SumPerkMagnitude(state.player, PerkEffect::DrawOnEliteWin);
    state.stats.pendingEliteDrawBonus = static_cast<int>(std::min<long long>(
        std::numeric_limits<int>::max(), std::max(0LL, bonus)));
}

} // namespace pz
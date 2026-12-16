#pragma once

#include "core/Rng.hpp"
#include "core/Types.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace pz {

// Outcome of a player action inside combat. The UI reacts to these results.
enum class CombatActionResult {
    Invalid,     // rejected: wrong phase, bad index, not enough AP/ammo, or dead target
    CardPlayed,  // the card resolved successfully
    QuickShot,   // the basic shot resolved successfully
    Reloaded,    // quick reload succeeded
    ConsumableUsed, // a tactical consumable resolved successfully
    TurnEnded,   // enemy turn resolved; a new player turn started (or phase moved to Victory/Defeat)
    Victory,     // combat ended: every enemy is down
    Defeat       // combat ended: player HP reached 0
};

// Deterministic turn-based combat resolver.
//
// Rules implemented here:
// - AP (3 per turn) and ammo are spent by cards; quick shots cost 1 AP and ammo.
// - Card damage = base damage + weapon bonus damage (+ hot_load perk); each hit can crit
//   (weapon crit chance + accessory crit bonus + deadeye/steady_hands perks, x1.5 damage).
// - Armor absorbs damage unless the attack ignores armor; bleed damage always ignores armor.
// - Enemy statuses: ArmorBreak (+35% damage taken), Bleed (damage over time),
//   Suppressed (-30% outgoing damage), Blinded (skips the next intent and interrupts charges).
// - Player statuses: Evade (negates one incoming attack per stack),
//   Suppressed (-30% player damage dealt; applied by enemy Debuff intents).
// - Statuses tick at the end of the round (after every enemy has acted).
// - Enemy intents follow EnemyDef.pattern cyclically: Attack, HeavyCharge, Defend,
//   Debuff, Heal, Summon.
class CombatEngine {
public:
    // Starts a new encounter for the given node type: builds enemies, resets the deck
    // from the player's master deck, applies combat-start perks, and draws the opening hand.
    void StartCombat(GameState& state, NodeType nodeType, Rng& rng);

    // Toggles selection of a hand card. Returns false when the index is out of range.
    bool SelectCard(GameState& state, std::size_t handIndex);

    // Plays the hand card at handIndex. targetIndex must reference a living enemy for
    // SingleEnemy cards and is ignored for AllEnemies/Self cards.
    CombatActionResult PlayCard(GameState& state, std::size_t handIndex,
                               std::size_t targetIndex, Rng& rng);

    // Basic attack on a living enemy: costs 1 AP and ammo, and can crit.
    CombatActionResult QuickShot(GameState& state, std::size_t targetIndex, Rng& rng);

    // Quick reload costs 1 AP and refills the current magazine.
    CombatActionResult Reload(GameState& state);

    // Uses and removes one tactical consumable from the player's inventory.
    CombatActionResult UseConsumable(GameState& state, std::size_t inventoryIndex);

    // Discards the hand, resolves every living enemy intent, ticks statuses, then starts
    // the next player turn (AP refilled, fresh hand drawn).
    CombatActionResult EndTurn(GameState& state, Rng& rng);

    static bool IsOver(const CombatState& combat);
    static int LivingEnemyCount(const CombatState& combat);

    // Opening hand size for the next combat: 5 + FirstTurnDraw perks + accessory bonuses
    // + any pending elite-win bonus.
    std::size_t OpeningHandSize(const GameState& state) const;

    // Called after winning an elite battle when the player owns the elite_intelligence
    // perk; the bonus is consumed by the next StartCombat as extra opening-hand cards.
    void GrantEliteWinDrawBonus(const GameState& state);

private:
    int pendingEliteDrawBonus_ = 0;
};

} // namespace pz
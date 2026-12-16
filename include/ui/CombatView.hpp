#pragma once

#include "core/Rng.hpp"
#include "core/Types.hpp"
#include "engine/CombatEngine.hpp"

#include <vector>

namespace pz {

// Outcome of a CombatView frame. App transitions immediately on Victory/Defeat;
// the view never draws its own end-of-battle overlay.
enum class CombatViewResult {
    None,
    Victory,
    Defeat
};

// Draws the combat screen below the HUD (y >= 84) and translates mouse input
// into CombatEngine actions:
// - Click a hand card to select/deselect it.
// - Click a living enemy: with a card selected it is played on that enemy
//   (SingleEnemy targets it; AllEnemies/Self ignore the target), otherwise a
//   free quick shot fires instead.
// - "打出卡牌" confirms Self/AllEnemies cards without needing a target click.
// - "結束回合" ends the player turn.
class CombatView {
public:
    CombatViewResult Draw(GameState& state, CombatEngine& engine, Rng& rng);

private:
    int viewedPile_ = 0; // 0: closed, 1: draw pile, 2: discard pile
    float handScrollOffset_ = 0.0f;
    int lastCardClickIndex_ = -1;
    double lastCardClickTime_ = -1.0;
    bool targetingMode_ = false;
    std::vector<float> cardLift_;
};

} // namespace pz

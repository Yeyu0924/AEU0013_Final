#pragma once

#include "core/Types.hpp"

#include <string>
#include <vector>

namespace pz {

enum class ModalAction {
    None,
    StateChanged,
    CompleteNode,
    PlayerDied,
    RewardResolved,
    LevelUpResolved
};

// Owns all non-combat overlays. State changes are applied directly to GameState;
// App consumes the returned action to complete nodes and persist the run.
class Modals {
public:
    bool IsOpen() const;
    bool IsRewardOpen() const;
    bool IsLevelUpOpen() const;

    void OpenShop(const GameState& state);
    void OpenEvent(const GameState& state);
    void OpenSafehouse();
    void OpenDeck();
    void OpenEquipment();
    void OpenReward(const GameState& state);
    void OpenLevelUp(const GameState& state);

    ModalAction Draw(GameState& state);

private:
    enum class Kind {
        None,
        Shop,
        ShopRemoveCard,
        Event,
        EventResult,
        Safehouse,
        SafehouseUpgrade,
        Deck,
        Equipment,
        Reward,
        LevelUp
    };

    enum class OfferKind { Weapon, Armor, Accessory, Consumable, Card };
    struct Offer {
        OfferKind kind = OfferKind::Card;
        std::string id;
        bool purchased = false;
    };

    Kind kind_ = Kind::None;
    Kind returnKind_ = Kind::None;
    ModalAction action_ = ModalAction::None;
    std::string eventId_;
    std::string eventFeedback_;
    std::vector<Offer> offers_;
    std::vector<std::string> rewardCardIds_;
    std::vector<std::string> perkChoices_;
    int shopRefreshes_ = 0;
    float scrollOffset_ = 0.0f;

    void GenerateOffers(const GameState& state);
    void DrawShop(GameState& state);
    void DrawCardList(GameState& state, bool removeMode, bool upgradeMode);
    void DrawEvent(GameState& state);
    void DrawEventResult(GameState& state);
    void DrawSafehouse(GameState& state);
    void DrawReward(GameState& state);
    void DrawLevelUp(GameState& state);
    void DrawEquipment(GameState& state);
    void DrawDeck(GameState& state);
    bool Purchase(GameState& state, Offer& offer);
    void ApplyPerk(GameState& state, const PerkDef& perk);
    void Close();
};

} // namespace pz

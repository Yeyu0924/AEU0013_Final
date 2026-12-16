#include "ui/Modals.hpp"

#include "core/Rng.hpp"
#include "data/GameData.hpp"
#include "engine/DeckEngine.hpp"
#include "engine/Sound.hpp"
#include "ui/Renderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace pz {
namespace {

void Label(const std::string& text, float x, float y, float size = 17.0f,
           Color color = Theme::Text) {
    DrawTextEx(RendererFont(), text.c_str(), {x, y}, size, 1.0f, color);
}

Rectangle CenteredPanel(float width, float height) {
    return {(static_cast<float>(GetScreenWidth()) - width) * 0.5f,
            (static_cast<float>(GetScreenHeight()) - height) * 0.5f, width, height};
}

void BeginOverlay(Rectangle panel, const std::string& title, Color titleColor = Theme::Cyan) {
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Fade(Theme::Background, 0.88f));
    DrawPanel(panel, true);
    Label(title, panel.x + 26.0f, panel.y + 20.0f, 25.0f, titleColor);
}

bool Contains(const std::vector<std::string>& values, const std::string& id) {
    return std::find(values.begin(), values.end(), id) != values.end();
}

int CountConsumables(const PlayerState& player) {
    return static_cast<int>(player.consumables.size());
}

std::uint32_t NextCardUid(const std::vector<CardInstance>& deck) {
    std::uint32_t candidate = 1U;
    while (std::any_of(deck.begin(), deck.end(), [candidate](const CardInstance& card) {
        return card.uid == candidate;
    })) {
        if (candidate == std::numeric_limits<std::uint32_t>::max()) return 0U;
        ++candidate;
    }
    return candidate;
}

void AddCard(PlayerState& player, const std::string& id) {
    if (GetCardDef(id) == nullptr) return;
    const std::uint32_t uid = NextCardUid(player.masterDeck);
    if (uid != 0U) player.masterDeck.push_back({uid, id, false});
}

std::string CategoryName(CardCategory category) {
    switch (category) {
        case CardCategory::Attack: return u8"攻擊";
        case CardCategory::Defense: return u8"防禦";
        case CardCategory::Tactical: return u8"戰術";
    }
    return u8"未知";
}

Color CategoryColor(CardCategory category) {
    switch (category) {
        case CardCategory::Attack: return Theme::Red;
        case CardCategory::Defense: return Theme::Cyan;
        case CardCategory::Tactical: return Theme::Amber;
    }
    return Theme::Text;
}

int WeaponAmmoCapacity(const PlayerState& player, const WeaponDef& weapon) {
    int capacity = weapon.maxAmmo;
    for (const std::string& id : player.perkIds) {
        const PerkDef* perk = GetPerkDef(id);
        if (perk != nullptr && perk->effect == PerkEffect::MaxAmmo) capacity += perk->magnitude;
    }
    return std::max(0, capacity);
}

int CurrentAmmoCapacity(const PlayerState& player) {
    int capacity = player.maxAmmo;
    for (const std::string& id : player.accessoryIds) {
        const AccessoryDef* accessory = GetAccessoryDef(id);
        if (accessory != nullptr) capacity += accessory->ammoBonus;
    }
    return std::max(0, capacity);
}

int ArmorMaximum(const PlayerState& player, const ArmorDef& armor) {
    int maximum = armor.maxArmor;
    for (const std::string& id : player.perkIds) {
        const PerkDef* perk = GetPerkDef(id);
        if (perk != nullptr && perk->effect == PerkEffect::MaxArmor) maximum += perk->magnitude;
    }
    return std::max(0, maximum);
}

} // namespace

bool Modals::IsOpen() const { return kind_ != Kind::None; }
bool Modals::IsRewardOpen() const { return kind_ == Kind::Reward; }
bool Modals::IsLevelUpOpen() const { return kind_ == Kind::LevelUp; }

void Modals::OpenShop(const GameState& state) {
    kind_ = Kind::Shop;
    shopRefreshes_ = 0;
    scrollOffset_ = 0.0f;
    GenerateOffers(state);
}

void Modals::OpenEvent(const GameState& state) {
    const auto& events = GetEventDefs();
    if (events.empty()) return;
    Rng rng(state.seed + ":event:" + std::to_string(state.map.currentNodeId));
    eventId_ = rng.Choose(events).id;
    eventFeedback_.clear();
    kind_ = Kind::Event;
}

void Modals::OpenSafehouse() {
    kind_ = Kind::Safehouse;
    scrollOffset_ = 0.0f;
}

void Modals::OpenDeck() {
    kind_ = Kind::Deck;
    scrollOffset_ = 0.0f;
}

void Modals::OpenEquipment() {
    kind_ = Kind::Equipment;
    scrollOffset_ = 0.0f;
}

void Modals::OpenReward(const GameState& state) {
    std::vector<CardDef> candidates;
    for (const CardDef& card : GetCardDefs()) {
        if (card.category == CardCategory::Tactical) candidates.push_back(card);
    }
    Rng rng(state.seed + ":reward:" + std::to_string(state.map.currentNodeId));
    rewardCardIds_.clear();
    if (!candidates.empty()) {
        const std::size_t count = std::min<std::size_t>(3U, candidates.size());
        for (const CardDef& card : rng.Sample(candidates, count)) rewardCardIds_.push_back(card.id);
    }
    kind_ = Kind::Reward;
}

void Modals::OpenLevelUp(const GameState& state) {
    std::vector<PerkDef> candidates;
    for (const PerkDef& perk : GetPerkDefs()) {
        if (!Contains(state.player.perkIds, perk.id)) candidates.push_back(perk);
    }
    Rng rng(state.seed + ":level:" + std::to_string(state.player.level) + ":" +
            std::to_string(state.map.currentNodeId));
    perkChoices_.clear();
    if (!candidates.empty()) {
        const std::size_t count = std::min<std::size_t>(3U, candidates.size());
        for (const PerkDef& perk : rng.Sample(candidates, count)) perkChoices_.push_back(perk.id);
    }
    kind_ = Kind::LevelUp;
}

void Modals::Close() {
    kind_ = Kind::None;
    returnKind_ = Kind::None;
    scrollOffset_ = 0.0f;
}

ModalAction Modals::Draw(GameState& state) {
    action_ = ModalAction::None;
    if (kind_ == Kind::None) return action_;
    if (IsKeyPressed(KEY_ESCAPE) && kind_ != Kind::EventResult) {
        if (kind_ == Kind::ShopRemoveCard || kind_ == Kind::SafehouseUpgrade) {
            kind_ = returnKind_;
            returnKind_ = Kind::None;
        } else if (kind_ == Kind::Shop || kind_ == Kind::Event || kind_ == Kind::Safehouse ||
                   kind_ == Kind::Deck || kind_ == Kind::Equipment) {
            Close();
        }
        return action_;
    }

    switch (kind_) {
        case Kind::Shop: DrawShop(state); break;
        case Kind::ShopRemoveCard: DrawCardList(state, true, false); break;
        case Kind::Event: DrawEvent(state); break;
        case Kind::EventResult: DrawEventResult(state); break;
        case Kind::Safehouse: DrawSafehouse(state); break;
        case Kind::SafehouseUpgrade: DrawCardList(state, false, true); break;
        case Kind::Deck: DrawDeck(state); break;
        case Kind::Equipment: DrawEquipment(state); break;
        case Kind::Reward: DrawReward(state); break;
        case Kind::LevelUp: DrawLevelUp(state); break;
        case Kind::None: break;
    }
    return action_;
}

void Modals::GenerateOffers(const GameState& state) {
    offers_.clear();
    Rng rng(state.seed + ":shop:" + std::to_string(state.map.currentNodeId) + ":" +
            std::to_string(shopRefreshes_));

    const auto addRandom = [&rng, this](OfferKind kind, const auto& values, const auto& getId) {
        if (values.empty()) return;
        const auto& selected = rng.Choose(values);
        const std::string id = getId(selected);
        if (std::none_of(offers_.begin(), offers_.end(), [&kind, &id](const Offer& offer) {
                return offer.kind == kind && offer.id == id;
            })) {
            offers_.push_back({kind, id, false});
        }
    };

    addRandom(OfferKind::Weapon, GetWeaponDefs(), [](const WeaponDef& value) { return value.id; });
    addRandom(OfferKind::Armor, GetArmorDefs(), [](const ArmorDef& value) { return value.id; });
    addRandom(OfferKind::Accessory, GetAccessoryDefs(), [](const AccessoryDef& value) { return value.id; });
    addRandom(OfferKind::Consumable, GetConsumableDefs(), [](const ConsumableDef& value) { return value.id; });

    std::vector<CardDef> tacticalCards;
    for (const CardDef& card : GetCardDefs()) {
        if (card.category == CardCategory::Tactical) tacticalCards.push_back(card);
    }
    addRandom(OfferKind::Card, tacticalCards, [](const CardDef& value) { return value.id; });

    const std::vector<OfferKind> bonusKinds = {OfferKind::Weapon, OfferKind::Armor,
        OfferKind::Accessory, OfferKind::Consumable, OfferKind::Card};
    for (int index = 0; index < 2; ++index) {
        const OfferKind kind = rng.Choose(bonusKinds);
        switch (kind) {
            case OfferKind::Weapon:
                addRandom(kind, GetWeaponDefs(), [](const WeaponDef& value) { return value.id; }); break;
            case OfferKind::Armor:
                addRandom(kind, GetArmorDefs(), [](const ArmorDef& value) { return value.id; }); break;
            case OfferKind::Accessory:
                addRandom(kind, GetAccessoryDefs(), [](const AccessoryDef& value) { return value.id; }); break;
            case OfferKind::Consumable:
                addRandom(kind, GetConsumableDefs(), [](const ConsumableDef& value) { return value.id; }); break;
            case OfferKind::Card:
                addRandom(kind, tacticalCards, [](const CardDef& value) { return value.id; }); break;
        }
    }
    scrollOffset_ = 0.0f;
}

bool Modals::Purchase(GameState& state, Offer& offer) {
    PlayerState& player = state.player;
    int price = 0;
    switch (offer.kind) {
        case OfferKind::Weapon: {
            const WeaponDef* item = GetWeaponDef(offer.id);
            if (item == nullptr || Contains(player.ownedWeaponIds, offer.id)) return false;
            price = item->price;
            if (player.money < price) return false;
            player.money -= price;
            player.ownedWeaponIds.push_back(item->id);
            player.weaponId = item->id;
            const int oldCapacity = CurrentAmmoCapacity(player);
            player.maxAmmo = WeaponAmmoCapacity(player, *item);
            const int newCapacity = CurrentAmmoCapacity(player);
            player.ammo = std::min(newCapacity,
                player.ammo + std::max(0, newCapacity - oldCapacity));
            offer.purchased = true;
            return true;
        }
        case OfferKind::Armor: {
            const ArmorDef* item = GetArmorDef(offer.id);
            if (item == nullptr || Contains(player.ownedArmorIds, offer.id)) return false;
            price = item->price;
            if (player.money < price) return false;
            player.money -= price;
            player.ownedArmorIds.push_back(item->id);
            player.armorId = item->id;
            player.maxArmor = ArmorMaximum(player, *item);
            player.armor = std::min(player.maxArmor, std::max(player.armor, item->battleStartArmor));
            offer.purchased = true;
            return true;
        }
        case OfferKind::Accessory: {
            const AccessoryDef* item = GetAccessoryDef(offer.id);
            if (item == nullptr || Contains(player.ownedAccessoryIds, offer.id)) return false;
            price = item->price;
            if (player.money < price) return false;
            player.money -= price;
            player.ownedAccessoryIds.push_back(item->id);
            if (player.accessoryIds.size() < 3U) player.accessoryIds.push_back(item->id);
            const WeaponDef* weapon = GetWeaponDef(player.weaponId);
            if (weapon != nullptr) player.maxAmmo = WeaponAmmoCapacity(player, *weapon);
            player.ammo = std::min(player.ammo, CurrentAmmoCapacity(player));
            offer.purchased = true;
            return true;
        }
        case OfferKind::Consumable: {
            const ConsumableDef* item = GetConsumableDef(offer.id);
            if (item == nullptr || CountConsumables(player) >= 3) return false;
            price = item->price;
            if (player.money < price) return false;
            player.money -= price;
            player.consumables.push_back(item->id);
            offer.purchased = true;
            return true;
        }
        case OfferKind::Card: {
            const CardDef* item = GetCardDef(offer.id);
            if (item == nullptr) return false;
            price = item->price;
            if (player.money < price) return false;
            const std::uint32_t uid = NextCardUid(player.masterDeck);
            if (uid == 0U) return false;
            player.money -= price;
            player.masterDeck.push_back({uid, item->id, false});
            offer.purchased = true;
            return true;
        }
    }
    return false;
}

void Modals::DrawShop(GameState& state) {
    const Rectangle panel = CenteredPanel(1080.0f, 600.0f);
    BeginOverlay(panel, u8"黑市軍火商 // BLACK MARKET", Theme::Amber);
    Label(TextFormat("AVAILABLE FUNDS  $%d", state.player.money), panel.x + 30.0f,
          panel.y + 59.0f, 17.0f, Theme::Amber);
    const float listY = panel.y + 94.0f;
    const float rowHeight = 55.0f;
    const Rectangle listBounds{panel.x + 24.0f, listY, panel.width - 48.0f, 390.0f};
    if (HitboxHovered(listBounds)) scrollOffset_ -= GetMouseWheelMove() * rowHeight;
    const float maxScroll = std::max(0.0f, static_cast<float>(offers_.size()) * rowHeight - listBounds.height);
    scrollOffset_ = std::clamp(scrollOffset_, 0.0f, maxScroll);
    BeginScissorMode(static_cast<int>(listBounds.x), static_cast<int>(listBounds.y),
                     static_cast<int>(listBounds.width), static_cast<int>(listBounds.height));
    for (std::size_t index = 0; index < offers_.size(); ++index) {
        Offer& offer = offers_[index];
        const float y = listY + static_cast<float>(index) * rowHeight - scrollOffset_;
        const Rectangle row{listBounds.x, y, listBounds.width, rowHeight - 4.0f};
        const bool hovered = HitboxHovered(row);
        DrawPanel(row, hovered);
        std::string name;
        std::string summary;
        int price = 0;
        bool unavailable = offer.purchased;
        switch (offer.kind) {
            case OfferKind::Weapon: {
                const WeaponDef* item = GetWeaponDef(offer.id);
                if (item != nullptr) {
                    name = item->name;
                    summary = TextFormat(u8"傷害 +%d | 彈匣 %d | 暴擊 %.0f%%", item->bonusDamage,
                                         item->maxAmmo, item->critChance * 100.0f);
                    price = item->price;
                    unavailable = unavailable || Contains(state.player.ownedWeaponIds, item->id);
                }
                break;
            }
            case OfferKind::Armor: {
                const ArmorDef* item = GetArmorDef(offer.id);
                if (item != nullptr) {
                    name = item->name;
                    summary = TextFormat(u8"護甲上限 %d | 戰鬥整備 %d", item->maxArmor,
                                         item->battleStartArmor);
                    price = item->price;
                    unavailable = unavailable || Contains(state.player.ownedArmorIds, item->id);
                }
                break;
            }
            case OfferKind::Accessory: {
                const AccessoryDef* item = GetAccessoryDef(offer.id);
                if (item != nullptr) {
                    name = item->name;
                    summary = item->description;
                    price = item->price;
                    unavailable = unavailable || Contains(state.player.ownedAccessoryIds, item->id);
                }
                break;
            }
            case OfferKind::Consumable: {
                const ConsumableDef* item = GetConsumableDef(offer.id);
                if (item != nullptr) {
                    name = item->name;
                    summary = item->description;
                    price = item->price;
                    unavailable = unavailable || CountConsumables(state.player) >= 3;
                }
                break;
            }
            case OfferKind::Card: {
                const CardDef* item = GetCardDef(offer.id);
                if (item != nullptr) {
                    name = item->name + " [" + CategoryName(item->category) + "]";
                    summary = item->description;
                    price = item->price;
                }
                break;
            }
        }
        Label(name, row.x + 12.0f, row.y + 5.0f, 17.0f,
              offer.purchased ? Theme::MutedText : Theme::Text);
        Label(summary, row.x + 12.0f, row.y + 29.0f, 14.0f, Theme::MutedText);
        const std::string priceLabel = offer.purchased ? u8"已售罄" : TextFormat("$ %d", price);
        if (DrawButton({row.x + row.width - 142.0f, row.y + 8.0f, 128.0f, 38.0f},
                       priceLabel.c_str(), !unavailable && state.player.money >= price)) {
            if (Purchase(state, offer)) action_ = ModalAction::StateChanged;
        }
    }
    EndScissorMode();

    if (DrawButton({panel.x + 28.0f, panel.y + panel.height - 70.0f, 200.0f, 46.0f},
                   u8"付費刪除卡牌", state.player.money >= 40 && state.player.masterDeck.size() > 1U)) {
        returnKind_ = Kind::Shop;
        kind_ = Kind::ShopRemoveCard;
        scrollOffset_ = 0.0f;
    }
    if (DrawButton({panel.x + 245.0f, panel.y + panel.height - 70.0f, 205.0f, 46.0f},
                   u8"重整貨架 $35", state.player.money >= 35)) {
        state.player.money -= 35;
        ++shopRefreshes_;
        GenerateOffers(state);
        action_ = ModalAction::StateChanged;
    }
    if (DrawButton({panel.x + panel.width - 234.0f, panel.y + panel.height - 70.0f,
                    205.0f, 46.0f}, u8"離開商店")) {
        Close();
        action_ = ModalAction::CompleteNode;
    }
}

void Modals::DrawCardList(GameState& state, bool removeMode, bool upgradeMode) {
    const Rectangle panel = CenteredPanel(1000.0f, 580.0f);
    const std::string title = removeMode ? u8"精簡牌組 // 選擇移除一張卡牌" :
        (upgradeMode ? u8"安全屋整備 // 選擇一張卡牌升級" : u8"牌組檢視 // MASTER DECK");
    BeginOverlay(panel, title, removeMode ? Theme::Red : Theme::Cyan);
    if (removeMode) Label(u8"費用 $40 | 至少保留 1 張卡牌", panel.x + 28.0f, panel.y + 58.0f, 15.0f, Theme::Amber);
    if (upgradeMode) Label(u8"每張卡只能強化一次；無可升級卡時可返回。", panel.x + 28.0f, panel.y + 58.0f, 15.0f, Theme::MutedText);
    const float listTop = panel.y + 91.0f;
    const Rectangle listBounds{panel.x + 24.0f, listTop, panel.width - 48.0f, 420.0f};
    if (HitboxHovered(listBounds)) scrollOffset_ -= GetMouseWheelMove() * 48.0f;
    const float maxScroll = std::max(0.0f, static_cast<float>(state.player.masterDeck.size()) * 48.0f - listBounds.height);
    scrollOffset_ = std::clamp(scrollOffset_, 0.0f, maxScroll);
    BeginScissorMode(static_cast<int>(listBounds.x), static_cast<int>(listBounds.y),
                     static_cast<int>(listBounds.width), static_cast<int>(listBounds.height));
    for (std::size_t index = 0; index < state.player.masterDeck.size(); ++index) {
        CardInstance& instance = state.player.masterDeck[index];
        const CardDef* definition = GetCardDef(instance.cardId);
        const float y = listTop + static_cast<float>(index) * 48.0f - scrollOffset_;
        const Rectangle row{listBounds.x, y, listBounds.width, 43.0f};
        const bool eligibleUpgrade = definition != nullptr && !instance.upgraded && definition->upgrade.available;
        const bool canSelect = !upgradeMode || eligibleUpgrade;
        DrawPanel(row, canSelect && HitboxHovered(row));
        const std::string name = definition != nullptr ? definition->name : instance.cardId;
        Label(TextFormat("%02d", static_cast<int>(index + 1U)), row.x + 12.0f, row.y + 11.0f, 16.0f, Theme::MutedText);
        Label(name + (instance.upgraded ? " +" : ""), row.x + 55.0f, row.y + 10.0f, 17.0f,
              definition != nullptr ? CategoryColor(definition->category) : Theme::Text);
        if (definition != nullptr) Label(definition->description, row.x + 330.0f, row.y + 12.0f, 14.0f, Theme::MutedText);
        if (removeMode && DrawButton({row.x + row.width - 156.0f, row.y + 5.0f, 144.0f, 34.0f},
                                     u8"移除此卡", state.player.masterDeck.size() > 1U &&
                                     state.player.money >= 40)) {
            state.player.money -= 40;
            state.player.masterDeck.erase(state.player.masterDeck.begin() + static_cast<std::ptrdiff_t>(index));
            kind_ = Kind::Shop;
            returnKind_ = Kind::None;
            scrollOffset_ = 0.0f;
            action_ = ModalAction::StateChanged;
            return;
        }
        if (upgradeMode && DrawButton({row.x + row.width - 156.0f, row.y + 5.0f, 144.0f, 34.0f},
                                      instance.upgraded ? u8"已強化" : u8"升級 +", eligibleUpgrade)) {
            if (UpgradeCard(instance)) {
                Close();
                action_ = ModalAction::CompleteNode;
                return;
            }
        }
        if (!upgradeMode && !removeMode && definition != nullptr) {
            const CardDef effective = GetEffectiveCardDef(*definition, instance.upgraded);
            Label(TextFormat("AP %d | AMMO %d | DMG %d", effective.apCost, effective.ammoCost,
                             effective.damage), row.x + row.width - 260.0f, row.y + 12.0f,
                  13.0f, Theme::MutedText);
        }
    }
    EndScissorMode();
    if (!upgradeMode && DrawButton({panel.x + panel.width - 158.0f, panel.y + panel.height - 58.0f,
                                    130.0f, 40.0f}, u8"返回", true)) {
        if (removeMode) kind_ = Kind::Shop;
        else Close();
        returnKind_ = Kind::None;
    }
    if (upgradeMode && state.player.masterDeck.empty()) {
        Label(u8"牌組目前沒有卡牌。", panel.x + 30.0f, panel.y + 130.0f, 18.0f, Theme::MutedText);
    }
}

void Modals::DrawEvent(GameState& state) {
    const EventDef* event = GetEventDef(eventId_);
    if (event == nullptr) {
        Close();
        action_ = ModalAction::CompleteNode;
        return;
    }
    const Rectangle panel = CenteredPanel(900.0f, 510.0f);
    BeginOverlay(panel, event->title, Theme::Amber);
    Label(event->narrative, panel.x + 32.0f, panel.y + 76.0f, 17.0f, Theme::Text);
    const float optionY = panel.y + 151.0f;
    const float optionHeight = 94.0f;
    for (std::size_t index = 0; index < event->options.size() && index < 3U; ++index) {
        const EventOption& option = event->options[index];
        const float y = optionY + static_cast<float>(index) * (optionHeight + 12.0f);
        const bool canPay = option.moneyDelta >= 0 || state.player.money >= -option.moneyDelta;
        DrawPanel({panel.x + 28.0f, y, panel.width - 56.0f, optionHeight}, HitboxHovered({panel.x + 28.0f, y, panel.width - 56.0f, optionHeight}));
        Label(option.label, panel.x + 44.0f, y + 13.0f, 19.0f, canPay ? Theme::Text : Theme::MutedText);
        Label(option.resultHint, panel.x + 44.0f, y + 50.0f, 15.0f, Theme::Amber);
        if (HitboxClicked({panel.x + 28.0f, y, panel.width - 56.0f, optionHeight}) && canPay) {
            Sound::play(SoundEvent::UiClick);
            PlayerState& player = state.player;
            const int oldHp = player.hp;
            const std::int64_t hpAfter = static_cast<std::int64_t>(player.hp) + option.hpDelta;
            player.hp = static_cast<int>(std::clamp<std::int64_t>(hpAfter, 0, player.maxHp));
            const std::int64_t moneyAfter = static_cast<std::int64_t>(player.money) + option.moneyDelta;
            player.money = static_cast<int>(std::clamp<std::int64_t>(moneyAfter, 0,
                std::numeric_limits<int>::max()));
            const std::int64_t expAfter = static_cast<std::int64_t>(player.exp) + option.expDelta;
            player.exp = static_cast<int>(std::clamp<std::int64_t>(expAfter, 0,
                std::numeric_limits<int>::max()));
            bool removed = false;
            if (option.removeRandomCard && player.masterDeck.size() > 1U) {
                Rng rng(state.seed + ":event-remove:" + event->id + ":" +
                        std::to_string(state.map.currentNodeId));
                const int selected = rng.UniformInt(0, static_cast<int>(player.masterDeck.size() - 1U));
                player.masterDeck.erase(player.masterDeck.begin() + selected);
                removed = true;
            }
            if (!option.rewardCardId.empty()) AddCard(player, option.rewardCardId);
            eventFeedback_ = TextFormat(u8"生命 %s%d，金錢 %+d，經驗 %+d。",
                player.hp >= oldHp ? "+" : "", player.hp - oldHp,
                option.moneyDelta, option.expDelta);
            if (!option.rewardCardId.empty()) {
                const CardDef* card = GetCardDef(option.rewardCardId);
                if (card != nullptr) eventFeedback_ += std::string(u8" 獲得卡牌：") + card->name + u8"。";
            }
            if (removed) eventFeedback_ += u8" 隨機移除 1 張牌。";
            if (option.removeRandomCard && !removed) eventFeedback_ += u8" 牌組僅剩 1 張，未移除卡牌。";
            if (player.hp <= 0) eventFeedback_ += u8" 生命歸零，行動失敗。";
            kind_ = Kind::EventResult;
            action_ = ModalAction::StateChanged;
            return;
        }
    }
    Label(TextFormat("FUNDS  $%d", state.player.money), panel.x + 32.0f, panel.y + panel.height - 48.0f,
          15.0f, Theme::Amber);
}

void Modals::DrawEventResult(GameState& state) {
    const Rectangle panel = CenteredPanel(760.0f, 330.0f);
    BeginOverlay(panel, u8"事件結算 // AFTER ACTION", state.player.hp > 0 ? Theme::Green : Theme::Red);
    Label(eventFeedback_, panel.x + 34.0f, panel.y + 102.0f, 19.0f, Theme::Text);
    Label(TextFormat("HP %d/%d   FUNDS $%d   EXP %d/%d", state.player.hp,
                     state.player.maxHp, state.player.money, state.player.exp, state.player.nextExp),
          panel.x + 34.0f, panel.y + 160.0f, 16.0f, Theme::MutedText);
    if (DrawButton({panel.x + panel.width - 244.0f, panel.y + panel.height - 72.0f,
                    208.0f, 48.0f}, state.player.hp > 0 ? u8"繼續行動" : u8"確認陣亡")) {
        const bool died = state.player.hp <= 0;
        Close();
        action_ = died ? ModalAction::PlayerDied : ModalAction::CompleteNode;
    }
}

void Modals::DrawSafehouse(GameState& state) {
    const Rectangle panel = CenteredPanel(900.0f, 500.0f);
    BeginOverlay(panel, u8"安全屋 // 選擇一項整備", Theme::Green);
    Label(u8"每次進入只能執行一次整備行動。", panel.x + 32.0f, panel.y + 68.0f, 16.0f, Theme::MutedText);
    const float x = panel.x + 32.0f;
    const float width = panel.width - 64.0f;
    const float buttonHeight = 76.0f;
    const float top = panel.y + 112.0f;
    const int healAmount = std::max(1, static_cast<int>(
        static_cast<std::int64_t>(state.player.maxHp) * 30 / 100));
    if (DrawButton({x, top, width, buttonHeight},
                   TextFormat(u8"包紮回血  +%d HP（目前 %d/%d）", healAmount,
                              state.player.hp, state.player.maxHp), state.player.hp < state.player.maxHp)) {
        state.player.hp = static_cast<int>(std::min<std::int64_t>(state.player.maxHp,
            static_cast<std::int64_t>(state.player.hp) + healAmount));
        Close();
        action_ = ModalAction::CompleteNode;
    }
    const bool canUpgrade = std::any_of(state.player.masterDeck.begin(), state.player.masterDeck.end(),
        [](const CardInstance& card) {
            const CardDef* def = GetCardDef(card.cardId);
            return !card.upgraded && def != nullptr && def->upgrade.available;
        });
    if (DrawButton({x, top + 92.0f, width, buttonHeight}, u8"升級指定卡牌（+）", canUpgrade)) {
        returnKind_ = Kind::Safehouse;
        kind_ = Kind::SafehouseUpgrade;
        scrollOffset_ = 0.0f;
    }
    const bool canMaintain = state.player.ammo < CurrentAmmoCapacity(state.player) ||
        state.player.armor < state.player.maxArmor;
    if (DrawButton({x, top + 184.0f, width, buttonHeight}, u8"槍械保養：補滿彈匣並修復 6 點護甲",
                   canMaintain)) {
        state.player.ammo = CurrentAmmoCapacity(state.player);
        state.player.armor = static_cast<int>(std::min<std::int64_t>(state.player.maxArmor,
            static_cast<std::int64_t>(state.player.armor) + 6));
        Close();
        action_ = ModalAction::CompleteNode;
    }
    if (DrawButton({panel.x + panel.width - 176.0f, panel.y + panel.height - 58.0f,
                    144.0f, 40.0f}, u8"離開", true)) {
        Close();
        action_ = ModalAction::CompleteNode;
    }
}

void Modals::DrawReward(GameState& state) {
    const Rectangle panel = CenteredPanel(1080.0f, 520.0f);
    BeginOverlay(panel, u8"戰後補給 // 選擇一張戰術卡", Theme::Amber);
    Label(u8"選擇一張加入永久牌組，或跳過本次獎勵。", panel.x + 30.0f,
          panel.y + 62.0f, 16.0f, Theme::MutedText);
    const float gap = 16.0f;
    const float cardWidth = (panel.width - 76.0f - gap * 2.0f) / 3.0f;
    const float cardY = panel.y + 112.0f;
    for (std::size_t index = 0; index < rewardCardIds_.size(); ++index) {
        const CardDef* card = GetCardDef(rewardCardIds_[index]);
        if (card == nullptr) continue;
        const float x = panel.x + 26.0f + static_cast<float>(index) * (cardWidth + gap);
        const Rectangle bounds{x, cardY, cardWidth, 300.0f};
        const bool hovered = HitboxHovered(bounds);
        DrawPanel(bounds, hovered);
        Label(CategoryName(card->category), x + 17.0f, cardY + 18.0f, 15.0f, CategoryColor(card->category));
        Label(card->name, x + 17.0f, cardY + 55.0f, 21.0f, Theme::Text);
        Label(card->description, x + 17.0f, cardY + 105.0f, 16.0f, Theme::MutedText);
        Label(TextFormat("AP %d | AMMO %d | PRICE $%d", card->apCost, card->ammoCost, card->price),
              x + 17.0f, cardY + 198.0f, 14.0f, Theme::Amber);
        if (DrawButton({x + 16.0f, cardY + 238.0f, cardWidth - 32.0f, 46.0f},
                       u8"選擇加入牌組")) {
            AddCard(state.player, card->id);
            Close();
            action_ = ModalAction::RewardResolved;
            return;
        }
    }
    if (DrawButton({panel.x + panel.width - 184.0f, panel.y + panel.height - 65.0f,
                    150.0f, 42.0f}, u8"跳過獎勵")) {
        Close();
        action_ = ModalAction::RewardResolved;
    }
}

void Modals::ApplyPerk(GameState& state, const PerkDef& perk) {
    PlayerState& player = state.player;
    if (Contains(player.perkIds, perk.id)) return;
    player.perkIds.push_back(perk.id);
    switch (perk.effect) {
        case PerkEffect::MaxHp:
            player.maxHp += perk.magnitude;
            player.hp = std::min(player.maxHp, player.hp + perk.magnitude);
            break;
        case PerkEffect::MaxArmor:
            player.maxArmor += perk.magnitude;
            player.armor = std::min(player.maxArmor, player.armor + perk.magnitude);
            break;
        case PerkEffect::MaxAmmo: {
            player.maxAmmo += perk.magnitude;
            player.ammo = std::min(CurrentAmmoCapacity(player), player.ammo + perk.magnitude);
            break;
        }
        case PerkEffect::StartingMoney:
            player.money += perk.magnitude;
            break;
        case PerkEffect::HealingBonus:
        case PerkEffect::BonusDamage:
        case PerkEffect::CritChance:
        case PerkEffect::FirstTurnDraw:
        case PerkEffect::ArmorOnCombatStart:
        case PerkEffect::DrawOnEliteWin:
            break;
    }
}

void Modals::DrawLevelUp(GameState& state) {
    const Rectangle panel = CenteredPanel(1030.0f, 490.0f);
    BeginOverlay(panel, TextFormat("FIELD PROMOTION // LEVEL %d", state.player.level), Theme::Green);
    Label(u8"選擇一項永久天賦。已擁有的天賦不會重複出現。", panel.x + 30.0f,
          panel.y + 62.0f, 16.0f, Theme::MutedText);
    const float gap = 14.0f;
    const float cardWidth = (panel.width - 76.0f - gap * 2.0f) / 3.0f;
    const float cardY = panel.y + 112.0f;
    for (std::size_t index = 0; index < perkChoices_.size(); ++index) {
        const PerkDef* perk = GetPerkDef(perkChoices_[index]);
        if (perk == nullptr) continue;
        const float x = panel.x + 26.0f + static_cast<float>(index) * (cardWidth + gap);
        const Rectangle bounds{x, cardY, cardWidth, 270.0f};
        DrawPanel(bounds, HitboxHovered(bounds));
        Label(perk->name, x + 16.0f, cardY + 25.0f, 20.0f, Theme::Green);
        Label(perk->description, x + 16.0f, cardY + 78.0f, 16.0f, Theme::Text);
        if (DrawButton({x + 16.0f, cardY + 196.0f, cardWidth - 32.0f, 48.0f}, u8"取得天賦")) {
            ApplyPerk(state, *perk);
            Close();
            action_ = ModalAction::LevelUpResolved;
            return;
        }
    }
    if (perkChoices_.empty()) {
        Label(u8"所有永久天賦皆已取得。", panel.x + 32.0f, cardY + 80.0f, 20.0f, Theme::MutedText);
        if (DrawButton({panel.x + panel.width - 190.0f, panel.y + panel.height - 64.0f,
                        155.0f, 42.0f}, u8"繼續行動")) {
            Close();
            action_ = ModalAction::LevelUpResolved;
        }
    }
}

void Modals::DrawEquipment(GameState& state) {
    const Rectangle panel = CenteredPanel(1100.0f, 590.0f);
    BeginOverlay(panel, u8"裝備欄 // LOADOUT", Theme::Cyan);
    const float colWidth = (panel.width - 80.0f) / 3.0f;
    const float top = panel.y + 68.0f;
    const float left = panel.x + 24.0f;
    const float rowHeight = 43.0f;

    Label(u8"武器庫", left + 6.0f, top, 18.0f, Theme::Amber);
    for (std::size_t index = 0; index < state.player.ownedWeaponIds.size() && index < 9U; ++index) {
        const WeaponDef* item = GetWeaponDef(state.player.ownedWeaponIds[index]);
        if (item == nullptr) continue;
        const float y = top + 32.0f + static_cast<float>(index) * rowHeight;
        const bool equipped = item->id == state.player.weaponId;
        const Rectangle row{left, y, colWidth, 38.0f};
        DrawPanel(row, equipped || HitboxHovered(row));
        Label(item->name, row.x + 8.0f, row.y + 3.0f, 14.0f, equipped ? Theme::Green : Theme::Text);
        Label(TextFormat("DMG +%d | MAG %d", item->bonusDamage, item->maxAmmo), row.x + 8.0f, row.y + 21.0f, 12.0f, Theme::MutedText);
        if (HitboxClicked(row) && !equipped) {
            Sound::play(SoundEvent::UiClick);
            const int oldAmmo = state.player.ammo;
            state.player.weaponId = item->id;
            state.player.maxAmmo = WeaponAmmoCapacity(state.player, *item);
            state.player.ammo = std::min(CurrentAmmoCapacity(state.player), oldAmmo);
            action_ = ModalAction::StateChanged;
        }
    }

    const float armorX = left + colWidth + 16.0f;
    Label(u8"防彈背心", armorX + 6.0f, top, 18.0f, Theme::Amber);
    for (std::size_t index = 0; index < state.player.ownedArmorIds.size() && index < 9U; ++index) {
        const ArmorDef* item = GetArmorDef(state.player.ownedArmorIds[index]);
        if (item == nullptr) continue;
        const float y = top + 32.0f + static_cast<float>(index) * rowHeight;
        const bool equipped = item->id == state.player.armorId;
        const Rectangle row{armorX, y, colWidth, 38.0f};
        DrawPanel(row, equipped || HitboxHovered(row));
        Label(item->name, row.x + 8.0f, row.y + 3.0f, 14.0f, equipped ? Theme::Green : Theme::Text);
        Label(TextFormat("ARM CAP %d | START %d", ArmorMaximum(state.player, *item), item->battleStartArmor),
              row.x + 8.0f, row.y + 21.0f, 12.0f, Theme::MutedText);
        if (HitboxClicked(row) && !equipped) {
            Sound::play(SoundEvent::UiClick);
            state.player.armorId = item->id;
            state.player.maxArmor = ArmorMaximum(state.player, *item);
            state.player.armor = std::min(state.player.maxArmor, state.player.armor);
            action_ = ModalAction::StateChanged;
        }
    }

    const float accessoryX = armorX + colWidth + 16.0f;
    Label(u8"戰術配件（最多裝備 3 件）", accessoryX + 6.0f, top, 17.0f, Theme::Amber);
    for (std::size_t index = 0; index < state.player.ownedAccessoryIds.size() && index < 9U; ++index) {
        const AccessoryDef* item = GetAccessoryDef(state.player.ownedAccessoryIds[index]);
        if (item == nullptr) continue;
        const float y = top + 32.0f + static_cast<float>(index) * rowHeight;
        const bool equipped = Contains(state.player.accessoryIds, item->id);
        const Rectangle row{accessoryX, y, colWidth, 38.0f};
        DrawPanel(row, equipped || HitboxHovered(row));
        Label(item->name + (equipped ? u8" [已裝備]" : ""), row.x + 8.0f, row.y + 3.0f, 14.0f,
              equipped ? Theme::Green : Theme::Text);
        Label(item->description, row.x + 8.0f, row.y + 21.0f, 12.0f, Theme::MutedText);
        if (HitboxClicked(row) && (equipped || state.player.accessoryIds.size() < 3U)) {
            Sound::play(SoundEvent::UiClick);
            if (equipped) {
                state.player.accessoryIds.erase(std::remove(state.player.accessoryIds.begin(),
                    state.player.accessoryIds.end(), item->id), state.player.accessoryIds.end());
            } else {
                state.player.accessoryIds.push_back(item->id);
            }
            const WeaponDef* weapon = GetWeaponDef(state.player.weaponId);
            if (weapon != nullptr) {
                state.player.maxAmmo = WeaponAmmoCapacity(state.player, *weapon);
                state.player.ammo = std::min(state.player.ammo, CurrentAmmoCapacity(state.player));
            }
            action_ = ModalAction::StateChanged;
        }
    }

    Label(TextFormat(u8"消耗品 %d/3", CountConsumables(state.player)), left + 6.0f,
          panel.y + panel.height - 86.0f, 16.0f, Theme::Amber);
    std::string consumableNames;
    for (std::size_t index = 0; index < state.player.consumables.size(); ++index) {
        const ConsumableDef* item = GetConsumableDef(state.player.consumables[index]);
        if (index != 0U) consumableNames += u8"、";
        consumableNames += item != nullptr ? item->name : state.player.consumables[index];
    }
    Label(consumableNames.empty() ? u8"目前沒有消耗品。" : consumableNames,
          left + 6.0f, panel.y + panel.height - 58.0f, 14.0f, Theme::Text);
    const WeaponDef* currentWeapon = GetWeaponDef(state.player.weaponId);
    Label(TextFormat("EQUIPPED  DMG +%d | AMMO %d/%d | ARMOR %d/%d",
                     currentWeapon != nullptr ? currentWeapon->bonusDamage : 0,
                     state.player.ammo, CurrentAmmoCapacity(state.player),
                     state.player.armor, state.player.maxArmor),
          armorX + 6.0f, panel.y + panel.height - 58.0f, 14.0f, Theme::Cyan);
    if (DrawButton({panel.x + panel.width - 154.0f, panel.y + panel.height - 54.0f,
                    126.0f, 38.0f}, u8"關閉")) Close();
}

void Modals::DrawDeck(GameState& state) {
    const Rectangle panel = CenteredPanel(1040.0f, 590.0f);
    BeginOverlay(panel, u8"牌組檢視 // MASTER DECK", Theme::Cyan);
    Label(TextFormat("TOTAL CARDS  %d", static_cast<int>(state.player.masterDeck.size())),
          panel.x + 30.0f, panel.y + 60.0f, 16.0f, Theme::MutedText);
    const float listTop = panel.y + 91.0f;
    const Rectangle listBounds{panel.x + 24.0f, listTop, panel.width - 48.0f, 424.0f};
    if (HitboxHovered(listBounds)) scrollOffset_ -= GetMouseWheelMove() * 55.0f;
    const float rowHeight = 55.0f;
    const float maxScroll = std::max(0.0f, static_cast<float>(state.player.masterDeck.size()) * rowHeight - listBounds.height);
    scrollOffset_ = std::clamp(scrollOffset_, 0.0f, maxScroll);
    BeginScissorMode(static_cast<int>(listBounds.x), static_cast<int>(listBounds.y),
                     static_cast<int>(listBounds.width), static_cast<int>(listBounds.height));
    for (std::size_t index = 0; index < state.player.masterDeck.size(); ++index) {
        const CardInstance& instance = state.player.masterDeck[index];
        const CardDef* definition = GetCardDef(instance.cardId);
        const float y = listTop + static_cast<float>(index) * rowHeight - scrollOffset_;
        const Rectangle row{listBounds.x, y, listBounds.width, rowHeight - 5.0f};
        DrawPanel(row, HitboxHovered(row));
        const std::string name = definition != nullptr ? definition->name : instance.cardId;
        const Color category = definition != nullptr ? CategoryColor(definition->category) : Theme::Text;
        Label(TextFormat("%02d", static_cast<int>(index + 1U)), row.x + 12.0f, row.y + 6.0f, 16.0f, Theme::MutedText);
        Label(name + (instance.upgraded ? " +" : ""), row.x + 58.0f, row.y + 5.0f, 17.0f, category);
        if (definition != nullptr) {
            const CardDef effective = GetEffectiveCardDef(*definition, instance.upgraded);
            Label(std::string("[") + CategoryName(definition->category) + "] " + definition->description,
                  row.x + 58.0f, row.y + 29.0f, 13.0f, Theme::MutedText);
            Label(TextFormat("AP %d | AMMO %d | DMG %d", effective.apCost, effective.ammoCost, effective.damage),
                  row.x + row.width - 232.0f, row.y + 10.0f, 13.0f, Theme::Text);
        }
    }
    EndScissorMode();
    if (DrawButton({panel.x + panel.width - 154.0f, panel.y + panel.height - 56.0f,
                    126.0f, 38.0f}, u8"關閉")) Close();
}

} // namespace pz

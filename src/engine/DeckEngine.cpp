#include "engine/DeckEngine.hpp"

#include "data/GameData.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace pz {
namespace {

std::vector<CardInstance>* ZoneCards(DeckPile& pile, CardZone zone) {
    switch (zone) {
        case CardZone::Draw: return &pile.drawPile;
        case CardZone::Hand: return &pile.hand;
        case CardZone::Discard: return &pile.discardPile;
        case CardZone::Exhaust: return &pile.exhaustPile;
    }
    return nullptr;
}

} // namespace

std::vector<CardInstance> CreateStarterDeck(ClassId classId, std::uint32_t firstUid) {
    const ClassDef* classDef = GetClassDef(classId);
    if (classDef == nullptr) throw std::invalid_argument("unknown class ID");
    if (classDef->starterCardIds.size() != 10U) {
        throw std::logic_error("class starter deck must contain exactly ten cards");
    }
    const std::uint64_t lastUid = static_cast<std::uint64_t>(firstUid) +
        (classDef->starterCardIds.empty() ? 0U : classDef->starterCardIds.size() - 1U);
    if (!classDef->starterCardIds.empty() && lastUid > std::numeric_limits<std::uint32_t>::max()) {
        throw std::overflow_error("starter card UID range overflows uint32_t");
    }

    std::vector<CardInstance> deck;
    deck.reserve(classDef->starterCardIds.size());
    std::uint32_t uid = firstUid;
    for (const std::string& cardId : classDef->starterCardIds) {
        if (GetCardDef(cardId) == nullptr) {
            throw std::logic_error("class starter deck references missing card: " + cardId);
        }
        deck.push_back({uid++, cardId, false});
    }
    return deck;
}

void ShuffleCards(std::vector<CardInstance>& cards, Rng& rng) {
    if (cards.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        throw std::length_error("deck is too large to shuffle");
    }
    // Fisher-Yates: each iteration chooses uniformly from [0, i - 1].
    for (std::size_t i = cards.size(); i > 1; --i) {
        const std::size_t selected = static_cast<std::size_t>(rng.UniformInt(0, static_cast<int>(i - 1)));
        using std::swap;
        swap(cards[i - 1], cards[selected]);
    }
}

void InitializeDeck(DeckPile& pile, const std::vector<CardInstance>& masterDeck, Rng& rng) {
    pile.drawPile = masterDeck;
    pile.hand.clear();
    pile.discardPile.clear();
    pile.exhaustPile.clear();
    ShuffleCards(pile.drawPile, rng);
}

void ShuffleDiscardIntoDrawPile(DeckPile& pile, Rng& rng) {
    if (pile.discardPile.empty()) return;
    pile.drawPile.insert(pile.drawPile.end(), pile.discardPile.begin(), pile.discardPile.end());
    pile.discardPile.clear();
    ShuffleCards(pile.drawPile, rng);
}

std::size_t DrawCards(DeckPile& pile, std::size_t count, Rng& rng) {
    std::size_t drawn = 0;
    while (drawn < count) {
        if (pile.drawPile.empty()) {
            if (pile.discardPile.empty()) break;
            ShuffleDiscardIntoDrawPile(pile, rng);
        }
        pile.hand.push_back(std::move(pile.drawPile.back()));
        pile.drawPile.pop_back();
        ++drawn;
    }
    return drawn;
}

bool MoveCard(DeckPile& pile, CardZone from, std::size_t index, CardZone to) {
    if (from == to) return false;
    std::vector<CardInstance>* source = ZoneCards(pile, from);
    std::vector<CardInstance>* destination = ZoneCards(pile, to);
    if (source == nullptr || destination == nullptr || index >= source->size()) return false;

    destination->reserve(destination->size() + 1U);
    destination->push_back(std::move((*source)[index]));
    source->erase(source->begin() + static_cast<std::ptrdiff_t>(index));
    return true;
}

bool MoveCardToDiscard(DeckPile& pile, std::size_t handIndex) {
    return MoveCard(pile, CardZone::Hand, handIndex, CardZone::Discard);
}

bool MoveCardToExhaust(DeckPile& pile, std::size_t handIndex) {
    return MoveCard(pile, CardZone::Hand, handIndex, CardZone::Exhaust);
}

bool MoveCardToHand(DeckPile& pile, CardZone from, std::size_t index) {
    if (from == CardZone::Hand) return false;
    return MoveCard(pile, from, index, CardZone::Hand);
}

bool UpgradeCard(CardInstance& card) {
    if (card.upgraded) return false;
    const CardDef* definition = GetCardDef(card.cardId);
    if (definition == nullptr || !definition->upgrade.available) return false;
    card.upgraded = true;
    return true;
}

bool UpgradeDeckCardByUid(std::vector<CardInstance>& deck, std::uint32_t uid) {
    auto found = std::find_if(deck.begin(), deck.end(), [uid](const CardInstance& card) {
        return card.uid == uid;
    });
    return found != deck.end() && UpgradeCard(*found);
}

} // namespace pz

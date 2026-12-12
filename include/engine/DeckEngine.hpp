#pragma once

#include "core/Rng.hpp"
#include "core/Types.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace pz {

enum class CardZone {
    Draw,
    Hand,
    Discard,
    Exhaust
};

std::vector<CardInstance> CreateStarterDeck(ClassId classId, std::uint32_t firstUid = 1);
void ShuffleCards(std::vector<CardInstance>& cards, Rng& rng);
void InitializeDeck(DeckPile& pile, const std::vector<CardInstance>& masterDeck, Rng& rng);

// Draws up to count cards, reshuffling discard into draw when the draw pile runs out.
std::size_t DrawCards(DeckPile& pile, std::size_t count, Rng& rng);
void ShuffleDiscardIntoDrawPile(DeckPile& pile, Rng& rng);

// Moves one card by zero-based index between piles. Moving to the same zone is rejected.
bool MoveCard(DeckPile& pile, CardZone from, std::size_t index, CardZone to);
bool MoveCardToDiscard(DeckPile& pile, std::size_t handIndex);
bool MoveCardToExhaust(DeckPile& pile, std::size_t handIndex);
bool MoveCardToHand(DeckPile& pile, CardZone from, std::size_t index);

// Upgrades a single card instance once; the upgraded values are resolved with GetEffectiveCardDef.
bool UpgradeCard(CardInstance& card);
bool UpgradeDeckCardByUid(std::vector<CardInstance>& deck, std::uint32_t uid);

} // namespace pz

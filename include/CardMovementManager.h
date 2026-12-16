#pragma once
#include "Card.h"
#include "Player.h"
#include "Field.h"
#include "MonsterCard.h"
#include "CardLocation.h"
#include <string>
#include <memory>
#include <array>

// [Design pattern] Result Object: success + message returned instead of throwing exceptions (same idea in SummonResult and
// BattleResult).
struct MoveResult {
    bool success;
    std::string message;
    CardLocation from;
    CardLocation to;
};

// [Design pattern] Facade / stateless service (all static).
// The central place that moves a card between hand, deck, zones, GY and banish, and keeps owner / controller / location in
// sync. Game code asks it to move cards instead of editing zones by hand.
class CardMovementManager {
public:
    // Core Unified Move Function
    static MoveResult moveCard(std::array<Player*, 2> players, Field& field,
                              std::shared_ptr<Card> card,
                              const CardLocation& destLoc,
                              DeckPlacement deckPlacement = DeckPlacement::SHUFFLE,
                              BattlePosition monsterPos = BattlePosition::FACEUP_ATTACK,
                              bool isSet = false,
                              int currentTurn = 1);

    // Standard Game Action Helpers
    static MoveResult drawCard(Player& player, int playerIdx);
    static MoveResult sendToGraveyard(std::array<Player*, 2> players, Field& field, std::shared_ptr<Card> card);
    static MoveResult banish(std::array<Player*, 2> players, Field& field, std::shared_ptr<Card> card, bool faceDown = false);
    static MoveResult returnToDeck(std::array<Player*, 2> players, Field& field, std::shared_ptr<Card> card, DeckPlacement placement = DeckPlacement::SHUFFLE);
    static MoveResult returnToHand(std::array<Player*, 2> players, Field& field, std::shared_ptr<Card> card);
    static MoveResult returnToExtraDeck(std::array<Player*, 2> players, Field& field, std::shared_ptr<Card> card, bool faceUp = false);

    // Xyz Material Operations
    static MoveResult attachAsXyzMaterial(Field& field, std::shared_ptr<Card> material, const CardLocation& hostMonsterLoc);
    static MoveResult detachXyzMaterial(std::array<Player*, 2> players, Field& field, const CardLocation& hostMonsterLoc, size_t materialIdx, const CardLocation& destLoc);

    // Pendulum Zone Operation (MR5: STZ 0 or STZ 4)
    static MoveResult placeInPendulumZone(std::array<Player*, 2> players, Field& field, std::shared_ptr<Card> card, int playerIdx, int zoneIdx);

    // Field Spell Operation
    static MoveResult activateFieldSpell(std::array<Player*, 2> players, Field& field, std::shared_ptr<Card> card, int playerIdx);
};

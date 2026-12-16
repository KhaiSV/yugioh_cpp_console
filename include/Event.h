#pragma once
#include <memory>
#include "CardLocation.h"

class Card;

enum class EventType {
    NONE,
    NORMAL_SUMMON,
    FLIP_SUMMON,
    SPECIAL_SUMMON,
    FLIPPED,           // a monster was turned face-up (Flip Summon or by being attacked): for Flip effects
    ATTACK_DECLARED,
    SENT_TO_GY
};

// Something that just happened in the duel. Effects use it as the trigger / response condition.
// [Design pattern] Observer / publish-subscribe event object.
// The game raises a GameEvent when something happens (summon, flip, attack declared, sent to GY...). Effects of type TRIGGER
// or response effects are the "subscribers": GameManager::processEvent() looks for the cards whose effects react to the event.
struct GameEvent {
    EventType type = EventType::NONE;
    int playerIdx = -1;                 // who did it: summoner / attacker / owner of the card sent
    std::shared_ptr<Card> card;         // summoned monster / attacker / card that was sent
    std::shared_ptr<Card> target;       // attack target (null = direct attack)
    CardLocation from;                  // SENT_TO_GY: where the card came from
    bool byBattle = false;              // SENT_TO_GY: destroyed by battle
    bool negated = false;               // set by effects that negate the summon / attack
    int protectedPlayer = -1;           // battle damage to this player is reduced to 0
};

inline bool isSummonEvent(EventType t) {
    return t == EventType::NORMAL_SUMMON || t == EventType::FLIP_SUMMON || t == EventType::SPECIAL_SUMMON;
}

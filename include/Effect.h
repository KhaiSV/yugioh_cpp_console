#pragma once
#include <string>
#include <functional>
#include <array>
#include <memory>
#include <vector>
#include "Event.h"

class Player;
class Field;
class Card;
class ChainManager;
class GameIO;

enum class EffectType {
    IGNITION,   // Spell Speed 1 (Main Phase)
    TRIGGER,    // Spell Speed 1 (Response to event)
    QUICK,      // Spell Speed 2 (Anytime)
    CONTINUOUS, // Does not start a chain
    CONDITION,  // Rules / Restrictions
    COUNTER     // Spell Speed 3
};

// Where the card has to be for the effect to be usable
enum EffectZone : int {
    Z_HAND = 1,
    Z_MONSTER = 2,      // face-up monster in a Monster Zone
    Z_SPELLTRAP = 4,    // S/T Zone (set or face-up) or Field Zone
    Z_GRAVE = 8
};

// What the effect does - used by negation effects ("negate an effect that searches...")
enum EffectTag : int {
    TAG_NONE = 0,
    TAG_SEARCH = 1,          // adds a card from the Deck to the hand
    TAG_SPECIAL_SUMMON = 2,
    TAG_DECK_TO_GY = 4,
    TAG_DRAW = 8,
    TAG_GRAVE = 16,          // uses cards in the Graveyard
    TAG_DESTROY = 32,
    TAG_SS_FROM_DECK = 64    // Special Summons from the Deck
};

// [Design pattern] Context / Parameter Object.
// Everything an effect needs to run (players, field, chain, GameIO, turn, event, source, targets) is bundled in one object,
// so an effect callback has a single, stable signature instead of a long parameter list.
struct EffectContext {
    std::array<Player*, 2> players;
    Field& field;
    int activatorIdx;
    ChainManager* chain;

    // Everything below is optional so older code (and tests) can keep using the 4-field form.
    GameIO* io = nullptr;                          // prompts / logging
    int turnCount = 0;
    int turnPlayer = 0;
    int phase = -1;                                // static_cast<int>(Phase)
    GameEvent* event = nullptr;                    // the event this effect responds to
    std::shared_ptr<Card> source;                  // card the effect belongs to
    std::vector<std::shared_ptr<Card>> targets;    // chosen on activation, used on resolution
    int linkIndex = -1;                            // chain link being resolved (0-based)
};

// [Design pattern] Strategy: the behaviour of an effect is injected as std::function callbacks (condition / activation /
// resolution) instead of one subclass per card. CardScripts creates the Effect objects and plugs the lambdas in.
using EffectFunc = std::function<void(EffectContext&)>;
using ConditionFunc = std::function<bool(const EffectContext&)>;
using ActivateFunc = std::function<bool(EffectContext&)>;   // pays costs / picks targets; false = cancelled

// [Design pattern] Strategy (behaviour = injected callbacks above) + Fluent Interface / Builder-style configuration
// (withZones(...).withTags(...).oncePerTurn(...) each return *this so a script reads as one chained expression).
class Effect {
private:
    std::string description;
    EffectType type;
    int spellSpeed;
    std::weak_ptr<Card> sourceCard;
    EffectFunc onResolve;
    ConditionFunc canActivate;

    int zones = Z_HAND | Z_MONSTER | Z_SPELLTRAP | Z_GRAVE;
    int tags = TAG_NONE;
    ActivateFunc onActivate;
    EventType triggerEvent = EventType::NONE;
    std::string oncePerTurnKey;

public:
    Effect(std::string desc, EffectType t, int speed, EffectFunc resolveFunc, ConditionFunc condFunc = nullptr);

    std::string getDescription() const;
    EffectType getType() const;
    int getSpellSpeed() const;

    void setSourceCard(std::shared_ptr<Card> card);
    std::shared_ptr<Card> getSourceCard() const;

    // Fluent configuration used by the card scripts
    Effect& withZones(int mask) { zones = mask; return *this; }
    Effect& withTags(int mask) { tags = mask; return *this; }
    Effect& withActivation(ActivateFunc f) { onActivate = std::move(f); return *this; }
    Effect& withTrigger(EventType e) { triggerEvent = e; return *this; }
    Effect& oncePerTurn(const std::string& key) { oncePerTurnKey = key; return *this; }

    int getZones() const { return zones; }
    int getTags() const { return tags; }
    EventType getTriggerEvent() const { return triggerEvent; }

    bool checkCondition(const EffectContext& ctx) const;   // includes the once-per-turn check
    // Called when the effect is activated: pays costs / chooses targets (fills ctx.targets) and marks the
    // once-per-turn use. Returns false if the player cancelled (nothing is used up in that case).
    bool activate(EffectContext& ctx) const;
    void resolve(EffectContext& ctx) const;

    static void resetOncePerTurnUsage();   // tests / new duel
};

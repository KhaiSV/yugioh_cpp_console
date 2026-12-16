#pragma once
#include <string>
#include <iostream>
#include <vector>
#include <memory>
#include "CardLocation.h"

enum class CardType {
    MONSTER,
    SPELL,
    TRAP
};

// [Design pattern] Inheritance + Polymorphism (abstract base class).
// Card is the common "is-a" type of the whole game: MonsterCard, SpellCard and TrapCard derive from it, and the rest of the
// code (Player, Field, ChainManager, CardMovementManager...) only handles shared_ptr<Card>. printInfo() is the pure virtual
// method each subclass overrides.
// [Design pattern] Composition: a card OWNS its Effect objects (see `effects`), it does not inherit behaviour from them.
class Card {
protected:
    std::string name;
    std::string description;
    CardType type;
    int owner;          // 0 (Player 1) or 1 (Player 2)
    int controller;     // 0 (Player 1) or 1 (Player 2)
    CardLocation location;
    bool faceDown;
    int cardId = 0;             // database (passcode) id, 0 if the card is not from the database
    std::string race;           // Spellcaster / Dragon ... or Quick-Play / Continuous ... for Spell/Trap
    std::string archetype;
    bool effectsNegated = false;     // negated until the end of the turn (Effect Veiler, Infinite Impermanence...)
    int turnPlaced = -1;             // turn the card was Set / put on the field (Set cards can't activate the same turn)
    bool scripted = false;           // true when the card has implemented effects
    bool negatesTraps = false;       // continuous: while face-up, Trap Cards cannot be activated
    std::weak_ptr<Card> equippedTo;  // Equip Spell: the monster it is attached to
    std::vector<std::shared_ptr<class Effect>> effects;

public:
    Card(std::string name, std::string description, CardType type, int owner = 0);
    virtual ~Card() = default;

    std::string getName() const;
    std::string getDescription() const;
    CardType getType() const;

    int getOwner() const;
    void setOwner(int newOwner);

    int getController() const;
    void setController(int newController);

    CardLocation getLocation() const;
    void setLocation(const CardLocation& newLoc);

    bool isFaceDown() const;
    void setFaceDown(bool fd);

    int getCardId() const { return cardId; }
    void setCardId(int id) { cardId = id; }
    const std::string& getRace() const { return race; }
    void setRace(const std::string& r) { race = r; }
    const std::string& getArchetype() const { return archetype; }
    void setArchetype(const std::string& a) { archetype = a; }

    bool isEffectNegated() const { return effectsNegated; }
    void setEffectsNegated(bool v) { effectsNegated = v; }
    int getTurnPlaced() const { return turnPlaced; }
    void setTurnPlaced(int t) { turnPlaced = t; }
    bool isScripted() const { return scripted; }
    void setScripted(bool v) { scripted = v; }
    bool doesNegateTraps() const { return negatesTraps; }
    void setNegatesTraps(bool v) { negatesTraps = v; }
    std::shared_ptr<Card> getEquippedTo() const { return equippedTo.lock(); }
    void setEquippedTo(const std::shared_ptr<Card>& c) { equippedTo = c; }

    void addEffect(std::shared_ptr<class Effect> effect);
    const std::vector<std::shared_ptr<class Effect>>& getEffects() const;

    virtual void printInfo() const = 0;
};

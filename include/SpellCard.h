#pragma once
#include "Card.h"

enum class SpellType {
    NORMAL, CONTINUOUS, EQUIP, FIELD, QUICK_PLAY, RITUAL
};

// [Design pattern] Inheritance / Polymorphism - concrete subclass of Card (overrides printInfo).
class SpellCard : public Card {
private:
    SpellType spellType;

public:
    SpellCard(std::string name, std::string description, SpellType spellType, int owner = 0);

    SpellType getSpellType() const;
    void printInfo() const override;
};

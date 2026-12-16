#pragma once
#include "Card.h"

enum class TrapType {
    NORMAL, CONTINUOUS, COUNTER
};

// [Design pattern] Inheritance / Polymorphism - concrete subclass of Card (overrides printInfo).
class TrapCard : public Card {
private:
    TrapType trapType;

public:
    TrapCard(std::string name, std::string description, TrapType trapType, int owner = 0);

    TrapType getTrapType() const;
    void printInfo() const override;
};

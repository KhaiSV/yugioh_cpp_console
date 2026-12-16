#pragma once
#include <memory>
#include <string>
#include "Card.h"
#include "MonsterCard.h"

class SpellTrapSlot {
private:
    std::shared_ptr<Card> card;
    bool faceDown;
    bool pendulumActive;

public:
    SpellTrapSlot();

    bool isEmpty() const;
    std::shared_ptr<Card> getCard() const;
    bool isFaceDown() const;
    void setFaceDown(bool fd) { faceDown = fd; }
    bool isPendulum() const;

    void place(std::shared_ptr<Card> newCard, bool isSet, bool asPendulum = false);
    std::shared_ptr<Card> clear();

    std::string getDisplayString(int zoneIdx) const;
};

#include "SpellTrapSlot.h"
#include <sstream>
#include <iomanip>

SpellTrapSlot::SpellTrapSlot()
    : card(nullptr), faceDown(false), pendulumActive(false) {}

bool SpellTrapSlot::isEmpty() const {
    return card == nullptr;
}

std::shared_ptr<Card> SpellTrapSlot::getCard() const {
    return card;
}

bool SpellTrapSlot::isFaceDown() const {
    return faceDown;
}

bool SpellTrapSlot::isPendulum() const {
    return pendulumActive;
}

void SpellTrapSlot::place(std::shared_ptr<Card> newCard, bool isSet, bool asPendulum) {
    card = newCard;
    faceDown = isSet;
    pendulumActive = asPendulum;
}

std::shared_ptr<Card> SpellTrapSlot::clear() {
    auto old = card;
    card = nullptr;
    faceDown = false;
    pendulumActive = false;
    return old;
}

std::string SpellTrapSlot::getDisplayString(int zoneIdx) const {
    if (isEmpty()) {
        if (zoneIdx == 0) return "[ P-L: Empty ]";
        if (zoneIdx == 4) return "[ P-R: Empty ]";
        return "[   Empty    ]";
    }

    if (faceDown) {
        return "[    SET     ]";
    }

    if (pendulumActive) {
        auto m = std::dynamic_pointer_cast<MonsterCard>(card);
        int sc = m ? m->getScale() : 0;
        std::string tag = (zoneIdx == 0) ? "PL" : "PR";
        std::string n = card->getName().substr(0, 5);
        return "[" + tag + " S" + std::to_string(sc) + ": " + n + "]";
    }

    std::string n = card->getName().substr(0, 10);
    std::stringstream ss;
    ss << "[" << std::setw(12) << n << "]";
    return ss.str();
}

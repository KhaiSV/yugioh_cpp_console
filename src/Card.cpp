#include "Card.h"

Card::Card(std::string name, std::string description, CardType type, int owner)
    : name(name),
      description(description),
      type(type),
      owner(owner),
      controller(owner),
      location(LocationType::MAIN_DECK, owner),
      faceDown(false) {}

std::string Card::getName() const { return name; }
std::string Card::getDescription() const { return description; }
CardType Card::getType() const { return type; }

int Card::getOwner() const { return owner; }
void Card::setOwner(int newOwner) { owner = newOwner; }

int Card::getController() const { return controller; }
void Card::setController(int newController) { controller = newController; }

CardLocation Card::getLocation() const { return location; }
void Card::setLocation(const CardLocation& newLoc) { location = newLoc; }

bool Card::isFaceDown() const { return faceDown; }
void Card::setFaceDown(bool fd) { faceDown = fd; }

void Card::addEffect(std::shared_ptr<class Effect> effect) {
    if (effect) {
        effects.push_back(effect);
    }
}

const std::vector<std::shared_ptr<class Effect>>& Card::getEffects() const {
    return effects;
}

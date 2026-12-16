#include "MonsterSlot.h"
#include <sstream>
#include <algorithm>

MonsterSlot::MonsterSlot()
    : card(nullptr),
      position(BattlePosition::FACEUP_ATTACK),
      turnSummoned(-1),
      changedPositionThisTurn(false),
      hasAttacked(false) {}

bool MonsterSlot::isEmpty() const {
    return card == nullptr;
}

std::shared_ptr<MonsterCard> MonsterSlot::getCard() const {
    return card;
}

BattlePosition MonsterSlot::getPosition() const {
    return position;
}

const std::vector<std::shared_ptr<Card>>& MonsterSlot::getOverlayMaterials() const {
    return overlayMaterials;
}

int MonsterSlot::getTurnSummoned() const {
    return turnSummoned;
}

bool MonsterSlot::hasChangedPositionThisTurn() const {
    return changedPositionThisTurn;
}

bool MonsterSlot::hasAttackedThisTurn() const {
    return hasAttacked;
}

void MonsterSlot::setAttacked(bool attacked) {
    hasAttacked = attacked;
}

void MonsterSlot::place(std::shared_ptr<MonsterCard> newCard, BattlePosition pos, int currentTurn,
                        const std::vector<std::shared_ptr<Card>>& materials) {
    card = newCard;
    // Link monsters can NEVER be in Defense position
    if (card && card->getCategory() == MonsterCategory::LINK) {
        position = BattlePosition::FACEUP_ATTACK;
    } else {
        position = pos;
    }
    turnSummoned = currentTurn;
    changedPositionThisTurn = false;
    hasAttacked = false;
    overlayMaterials = materials;
}

std::shared_ptr<MonsterCard> MonsterSlot::clear() {
    auto oldCard = card;
    card = nullptr;
    overlayMaterials.clear();
    turnSummoned = -1;
    changedPositionThisTurn = false;
    hasAttacked = false;
    return oldCard;
}

bool MonsterSlot::changePosition(BattlePosition newPos) {
    if (isEmpty()) return false;
    // Link monsters cannot be in defense
    if (card->getCategory() == MonsterCategory::LINK &&
        (newPos == BattlePosition::FACEUP_DEFENSE || newPos == BattlePosition::FACEDOWN_DEFENSE)) {
        return false;
    }
    if (position == newPos) return false;

    position = newPos;
    changedPositionThisTurn = true;
    return true;
}

void MonsterSlot::resetTurnFlags() {
    changedPositionThisTurn = false;
    hasAttacked = false;
}

void MonsterSlot::attachMaterial(std::shared_ptr<Card> material) {
    if (material) {
        overlayMaterials.push_back(material);
    }
}

std::shared_ptr<Card> MonsterSlot::detachMaterial(size_t index) {
    if (index >= overlayMaterials.size()) return nullptr;
    auto mat = overlayMaterials[index];
    overlayMaterials.erase(overlayMaterials.begin() + index);
    return mat;
}

bool MonsterSlot::detachMaterial(std::shared_ptr<Card> targetCard) {
    auto it = std::find(overlayMaterials.begin(), overlayMaterials.end(), targetCard);
    if (it != overlayMaterials.end()) {
        overlayMaterials.erase(it);
        return true;
    }
    return false;
}

std::string MonsterSlot::getDisplayString() const {
    if (isEmpty()) return "[ Empty ]";

    std::stringstream ss;
    if (position == BattlePosition::FACEDOWN_DEFENSE) {
        return "[ SET ]";
    }

    std::string posStr = (position == BattlePosition::FACEUP_ATTACK) ? "ATK" : "DEF";
    ss << "[" << card->getName() << " (" << posStr << ")";
    if (card->getCategory() == MonsterCategory::XYZ) {
        ss << " (" << overlayMaterials.size() << " mat)";
    }
    ss << "]";
    return ss.str();
}

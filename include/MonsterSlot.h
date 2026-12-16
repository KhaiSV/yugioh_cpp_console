#pragma once
#include "MonsterCard.h"
#include <vector>
#include <memory>

// [Design pattern] Composition: a slot HAS a card, its battle position, its Xyz materials and its per-turn flags.
// The state of "a monster on the field" lives in the slot, not in the Card object.
class MonsterSlot {
private:
    std::shared_ptr<MonsterCard> card;
    BattlePosition position;
    std::vector<std::shared_ptr<Card>> overlayMaterials;
    int turnSummoned;
    bool changedPositionThisTurn;
    bool hasAttacked;

public:
    MonsterSlot();

    bool isEmpty() const;
    std::shared_ptr<MonsterCard> getCard() const;
    BattlePosition getPosition() const;
    const std::vector<std::shared_ptr<Card>>& getOverlayMaterials() const;
    int getTurnSummoned() const;
    bool hasChangedPositionThisTurn() const;
    bool hasAttackedThisTurn() const;
    void setAttacked(bool attacked);

    void place(std::shared_ptr<MonsterCard> newCard, BattlePosition pos, int currentTurn,
               const std::vector<std::shared_ptr<Card>>& materials = {});
    std::shared_ptr<MonsterCard> clear();

    bool changePosition(BattlePosition newPos);
    void resetTurnFlags();

    void attachMaterial(std::shared_ptr<Card> material);
    std::shared_ptr<Card> detachMaterial(size_t index);
    bool detachMaterial(std::shared_ptr<Card> targetCard);

    std::string getDisplayString() const;
};

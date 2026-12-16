#include "CardMovementManager.h"
#include <iostream>

MoveResult CardMovementManager::moveCard(std::array<Player*, 2> players, Field& field,
                                        std::shared_ptr<Card> card,
                                        const CardLocation& destLoc,
                                        DeckPlacement deckPlacement,
                                        BattlePosition monsterPos,
                                        bool isSet,
                                        int currentTurn) {
    if (!card) {
        return {false, "Cannot move null card.", {}, {}};
    }

    CardLocation fromLoc = card->getLocation();
    CardLocation actualDest = destLoc;
    int owner = card->getOwner();

    // OCG Special Rule: Pendulum Monster sent from FIELD to GRAVEYARD goes to FACE-UP EXTRA DECK!
    if (actualDest.type == LocationType::GRAVEYARD && fromLoc.isFieldLocation()) {
        auto monsterCard = std::dynamic_pointer_cast<MonsterCard>(card);
        if (monsterCard && monsterCard->getCategory() == MonsterCategory::PENDULUM) {
            actualDest.type = LocationType::EXTRA_DECK_FACEUP;
            actualDest.playerIdx = owner;
        }
    }

    // 1. Departure from source location
    if (fromLoc.type == LocationType::MAIN_MONSTER_ZONE || fromLoc.type == LocationType::EXTRA_MONSTER_ZONE) {
        // If monster had Xyz materials attached, detach and send them to their owners' GY!
        MonsterSlot* slot = (fromLoc.type == LocationType::MAIN_MONSTER_ZONE) ?
            field.getMMZSlot(fromLoc.playerIdx, fromLoc.zoneIdx) :
            field.getEMZSlot(fromLoc.zoneIdx);

        if (slot && !slot->isEmpty()) {
            for (const auto& mat : slot->getOverlayMaterials()) {
                players[mat->getOwner()]->sendToGraveyard(mat);
                mat->setLocation({LocationType::GRAVEYARD, mat->getOwner()});
            }
        }
        field.removeCardFromLocation(fromLoc);
    } else if (fromLoc.type == LocationType::SPELL_TRAP_ZONE ||
               fromLoc.type == LocationType::PENDULUM_ZONE ||
               fromLoc.type == LocationType::FIELD_SPELL_ZONE) {
        field.removeCardFromLocation(fromLoc);
    } else if (fromLoc.type == LocationType::HAND) {
        players[fromLoc.playerIdx]->removeCardFromHand(card);
    } else if (fromLoc.type == LocationType::MAIN_DECK) {
        players[fromLoc.playerIdx]->removeCardFromDeck(card);
    } else if (fromLoc.type == LocationType::EXTRA_DECK_FACEDOWN || fromLoc.type == LocationType::EXTRA_DECK_FACEUP) {
        players[fromLoc.playerIdx]->removeFromExtraDeck(card);
    } else if (fromLoc.type == LocationType::GRAVEYARD) {
        players[fromLoc.playerIdx]->removeFromGraveyard(card);
    } else if (fromLoc.type == LocationType::BANISHED_FACEUP || fromLoc.type == LocationType::BANISHED_FACEDOWN) {
        players[fromLoc.playerIdx]->removeFromBanished(card);
    } else if (fromLoc.type == LocationType::XYZ_MATERIAL) {
        MonsterSlot* slot = (fromLoc.playerIdx < 0 || fromLoc.type == LocationType::EXTRA_MONSTER_ZONE) ?
            field.getEMZSlot(fromLoc.zoneIdx) :
            field.getMMZSlot(fromLoc.playerIdx, fromLoc.zoneIdx);
        if (slot) slot->detachMaterial(card);
    }

    // 2. Arrival at destination location
    bool placedSuccessfully = false;

    switch (actualDest.type) {
        case LocationType::MAIN_DECK:
            players[owner]->addCardToDeck(card, deckPlacement);
            card->setLocation({LocationType::MAIN_DECK, owner});
            card->setController(owner);
            placedSuccessfully = true;
            break;

        case LocationType::EXTRA_DECK_FACEDOWN:
            players[owner]->addCardToExtraDeck(card, false);
            card->setLocation({LocationType::EXTRA_DECK_FACEDOWN, owner});
            card->setController(owner);
            placedSuccessfully = true;
            break;

        case LocationType::EXTRA_DECK_FACEUP:
            players[owner]->addCardToExtraDeck(card, true);
            card->setLocation({LocationType::EXTRA_DECK_FACEUP, owner});
            card->setController(owner);
            placedSuccessfully = true;
            break;

        case LocationType::HAND:
            players[owner]->addCardToHand(card);
            card->setLocation({LocationType::HAND, owner});
            card->setController(owner);
            placedSuccessfully = true;
            break;

        case LocationType::GRAVEYARD:
            players[owner]->sendToGraveyard(card);
            card->setLocation({LocationType::GRAVEYARD, owner});
            card->setController(owner);
            placedSuccessfully = true;
            break;

        case LocationType::BANISHED_FACEUP:
            players[owner]->banishCard(card, false);
            card->setFaceDown(false);
            card->setLocation({LocationType::BANISHED_FACEUP, owner});
            card->setController(owner);
            placedSuccessfully = true;
            break;

        case LocationType::BANISHED_FACEDOWN:
            players[owner]->banishCard(card, true);
            card->setFaceDown(true);
            card->setLocation({LocationType::BANISHED_FACEDOWN, owner});
            card->setController(owner);
            placedSuccessfully = true;
            break;

        case LocationType::MAIN_MONSTER_ZONE: {
            auto m = std::dynamic_pointer_cast<MonsterCard>(card);
            if (!m) return {false, "Only monster cards can be placed in Main Monster Zone.", fromLoc, actualDest};
            placedSuccessfully = field.placeMonster(actualDest.playerIdx,
                {ZoneType::MAIN_MONSTER, actualDest.playerIdx, actualDest.zoneIdx}, m, monsterPos, currentTurn);
            if (placedSuccessfully) {
                card->setController(actualDest.playerIdx);
                card->setLocation(actualDest);
            }
            break;
        }

        case LocationType::EXTRA_MONSTER_ZONE: {
            auto m = std::dynamic_pointer_cast<MonsterCard>(card);
            if (!m) return {false, "Only monster cards can be placed in Extra Monster Zone.", fromLoc, actualDest};
            placedSuccessfully = field.placeMonster(actualDest.playerIdx,
                {ZoneType::EXTRA_MONSTER, actualDest.playerIdx, actualDest.zoneIdx}, m, monsterPos, currentTurn);
            if (placedSuccessfully) {
                card->setController(actualDest.playerIdx);
                card->setLocation(actualDest);
            }
            break;
        }

        case LocationType::SPELL_TRAP_ZONE:
            placedSuccessfully = field.placeSpellTrap(actualDest.playerIdx, actualDest.zoneIdx, card, isSet);
            if (placedSuccessfully) {
                card->setController(actualDest.playerIdx);
                card->setLocation(actualDest);
            }
            break;

        case LocationType::PENDULUM_ZONE:
            placedSuccessfully = field.placePendulum(actualDest.playerIdx, actualDest.zoneIdx, card);
            if (placedSuccessfully) {
                card->setController(actualDest.playerIdx);
                card->setLocation(actualDest);
            }
            break;

        case LocationType::FIELD_SPELL_ZONE: {
            auto oldFieldSpell = field.getFieldSpell(actualDest.playerIdx);
            if (oldFieldSpell) {
                // Sending previous field spell to its owner's GY
                moveCard(players, field, oldFieldSpell, {LocationType::GRAVEYARD, oldFieldSpell->getOwner()});
            }
            placedSuccessfully = field.placeFieldSpell(actualDest.playerIdx, card);
            if (placedSuccessfully) {
                card->setController(actualDest.playerIdx);
                card->setLocation(actualDest);
            }
            break;
        }

        case LocationType::XYZ_MATERIAL: {
            MonsterSlot* slot = (actualDest.type == LocationType::EXTRA_MONSTER_ZONE) ?
                field.getEMZSlot(actualDest.zoneIdx) :
                field.getMMZSlot(actualDest.playerIdx, actualDest.zoneIdx);
            if (slot && !slot->isEmpty()) {
                slot->attachMaterial(card);
                actualDest.overlayIdx = static_cast<int>(slot->getOverlayMaterials().size()) - 1;
                card->setLocation(actualDest);
                placedSuccessfully = true;
            }
            break;
        }
    }

    if (!placedSuccessfully) {
        return {false, "Failed to place card at destination: " + actualDest.toString(), fromLoc, actualDest};
    }

    std::string msg = "Moved " + card->getName() + " from " + fromLoc.toString() + " to " + actualDest.toString();
    return {true, msg, fromLoc, actualDest};
}

MoveResult CardMovementManager::drawCard(Player& player, int playerIdx) {
    if (player.getDeckCount() == 0) {
        return {false, player.getName() + " has no cards in deck to draw!", {LocationType::MAIN_DECK, playerIdx}, {}};
    }
    auto card = player.removeTopDeck();
    player.addCardToHand(card);
    card->setLocation({LocationType::HAND, playerIdx});
    card->setController(playerIdx);
    return {true, player.getName() + " drew " + card->getName() + "!",
            {LocationType::MAIN_DECK, playerIdx}, {LocationType::HAND, playerIdx}};
}

MoveResult CardMovementManager::sendToGraveyard(std::array<Player*, 2> players, Field& field, std::shared_ptr<Card> card) {
    if (!card) return {false, "Null card", {}, {}};
    return moveCard(players, field, card, {LocationType::GRAVEYARD, card->getOwner()});
}

MoveResult CardMovementManager::banish(std::array<Player*, 2> players, Field& field, std::shared_ptr<Card> card, bool faceDown) {
    if (!card) return {false, "Null card", {}, {}};
    LocationType t = faceDown ? LocationType::BANISHED_FACEDOWN : LocationType::BANISHED_FACEUP;
    return moveCard(players, field, card, {t, card->getOwner()});
}

MoveResult CardMovementManager::returnToDeck(std::array<Player*, 2> players, Field& field, std::shared_ptr<Card> card, DeckPlacement placement) {
    if (!card) return {false, "Null card", {}, {}};
    return moveCard(players, field, card, {LocationType::MAIN_DECK, card->getOwner()}, placement);
}

MoveResult CardMovementManager::returnToHand(std::array<Player*, 2> players, Field& field, std::shared_ptr<Card> card) {
    if (!card) return {false, "Null card", {}, {}};
    return moveCard(players, field, card, {LocationType::HAND, card->getOwner()});
}

MoveResult CardMovementManager::returnToExtraDeck(std::array<Player*, 2> players, Field& field, std::shared_ptr<Card> card, bool faceUp) {
    if (!card) return {false, "Null card", {}, {}};
    LocationType t = faceUp ? LocationType::EXTRA_DECK_FACEUP : LocationType::EXTRA_DECK_FACEDOWN;
    return moveCard(players, field, card, {t, card->getOwner()});
}

MoveResult CardMovementManager::attachAsXyzMaterial(Field& field, std::shared_ptr<Card> material, const CardLocation& hostMonsterLoc) {
    if (!material) return {false, "Null material", {}, {}};
    MonsterSlot* slot = field.getMonsterSlot({
        hostMonsterLoc.type == LocationType::EXTRA_MONSTER_ZONE ? ZoneType::EXTRA_MONSTER : ZoneType::MAIN_MONSTER,
        hostMonsterLoc.playerIdx,
        hostMonsterLoc.zoneIdx
    });
    if (!slot || slot->isEmpty()) {
        return {false, "Host monster slot is invalid or empty.", material->getLocation(), hostMonsterLoc};
    }
    slot->attachMaterial(material);
    material->setLocation({LocationType::XYZ_MATERIAL, hostMonsterLoc.playerIdx, hostMonsterLoc.zoneIdx,
                           static_cast<int>(slot->getOverlayMaterials().size()) - 1});
    return {true, "Attached " + material->getName() + " as Xyz Material.", material->getLocation(), hostMonsterLoc};
}

MoveResult CardMovementManager::detachXyzMaterial(std::array<Player*, 2> players, Field& field, const CardLocation& hostMonsterLoc, size_t materialIdx, const CardLocation& destLoc) {
    MonsterSlot* slot = field.getMonsterSlot({
        hostMonsterLoc.type == LocationType::EXTRA_MONSTER_ZONE ? ZoneType::EXTRA_MONSTER : ZoneType::MAIN_MONSTER,
        hostMonsterLoc.playerIdx,
        hostMonsterLoc.zoneIdx
    });
    if (!slot || slot->isEmpty()) {
        return {false, "Host monster slot is invalid or empty.", hostMonsterLoc, destLoc};
    }
    const auto& mats = slot->getOverlayMaterials();
    if (materialIdx >= mats.size()) {
        return {false, "Material index out of range.", hostMonsterLoc, destLoc};
    }
    auto mat = mats[materialIdx];
    return moveCard(players, field, mat, destLoc);
}

MoveResult CardMovementManager::placeInPendulumZone(std::array<Player*, 2> players, Field& field, std::shared_ptr<Card> card, int playerIdx, int zoneIdx) {
    if (zoneIdx != 0 && zoneIdx != 4) {
        return {false, "Pendulum Zones must be STZ 0 (Left) or STZ 4 (Right).", card ? card->getLocation() : CardLocation{}, {}};
    }
    return moveCard(players, field, card, {LocationType::PENDULUM_ZONE, playerIdx, zoneIdx});
}

MoveResult CardMovementManager::activateFieldSpell(std::array<Player*, 2> players, Field& field, std::shared_ptr<Card> card, int playerIdx) {
    return moveCard(players, field, card, {LocationType::FIELD_SPELL_ZONE, playerIdx, 0});
}

#include "SummonEngine.h"
#include <iostream>
#include <numeric>
#include <algorithm>

namespace {
bool hasDuplicates(const std::vector<ZoneLocation>& v) {
    for (size_t i = 0; i < v.size(); ++i)
        for (size_t j = i + 1; j < v.size(); ++j)
            if (v[i] == v[j]) return true;
    return false;
}

bool contains(const std::vector<ZoneLocation>& zones, const ZoneLocation& z) {
    for (const auto& x : zones) if (x == z) return true;
    return false;
}

// Sends a removed monster (and anything overlaid beneath it) to its owner's graveyard.
void sendMonsterAndMaterialsToGY(Player& player, const std::vector<std::shared_ptr<Card>>& overlays,
                                 const std::shared_ptr<MonsterCard>& monster) {
    for (const auto& mat : overlays) player.sendToGraveyard(mat);
    player.sendToGraveyard(monster);
}
} // namespace

std::vector<ZoneLocation> SummonEngine::getZonesAfterRemoval(const Field& field, int playerIdx,
                                                             MonsterCategory category,
                                                             const std::vector<ZoneLocation>& removed) {
// [Design pattern] Prototype / what-if simulation: copy the Field, apply the removal on the copy, and ask the copy for legal
// zones. The real board is never touched until the summon is confirmed.
    Field simulated = field; // cheap: slots only hold shared_ptrs; cards themselves are untouched
    for (const auto& loc : removed) simulated.removeMonster(loc);
    return simulated.getAvailableSummonZones(playerIdx, category, true);
}

int SummonEngine::getRequiredTributes(const MonsterCard& card) {
    int lvl = card.getLevel();
    if (lvl <= 4) return 0;
    if (lvl <= 6) return 1;
    return 2;
}

bool SummonEngine::canNormalSummon(const Player& player, const MonsterCard& card) {
    if (player.getNormalSummonsLeft() <= 0) return false;
    if (!card.canBeNormalSummoned()) return false;
    return true;
}

SummonResult SummonEngine::performNormalSummon(Player& player, Field& field, int playerIdx,
                                              std::shared_ptr<MonsterCard> card,
                                              int targetMMZ,
                                              BattlePosition position,
                                              const std::vector<ZoneLocation>& tributes,
                                              int currentTurn) {
    if (!canNormalSummon(player, *card)) {
        return {false, "No normal summons remaining this turn or card is an Extra Deck monster."};
    }

    if (targetMMZ < 0 || targetMMZ > 4) {
        return {false, "Invalid monster zone."};
    }

    int reqTributes = getRequiredTributes(*card);
    if (static_cast<int>(tributes.size()) != reqTributes) {
        return {false, "Incorrect number of tributes provided. Requires: " + std::to_string(reqTributes)};
    }

    if (hasDuplicates(tributes)) {
        return {false, "The same monster cannot be tributed twice."};
    }

    // Validate and collect tributes
    for (const auto& tribLoc : tributes) {
        const MonsterSlot* slot = field.getMonsterSlot(tribLoc);
        if (!slot || slot->isEmpty()) {
            return {false, "Tribute target is empty or invalid."};
        }
    }

    // Check if target zone is empty or will become empty by tribute
    bool targetVacatedByTribute = false;
    for (const auto& tribLoc : tributes) {
        if (tribLoc.type == ZoneType::MAIN_MONSTER && tribLoc.playerIndex == playerIdx && tribLoc.index == targetMMZ) {
            targetVacatedByTribute = true;
            break;
        }
    }

    if (!field.isMMZEmpty(playerIdx, targetMMZ) && !targetVacatedByTribute) {
        return {false, "Target Main Monster Zone is already occupied."};
    }

    // Execute Tributes: remove from field and send to player's Graveyard
    for (const auto& tribLoc : tributes) {
        std::vector<std::shared_ptr<Card>> overlays = field.getMonsterSlot(tribLoc)->getOverlayMaterials();
        auto tributedCard = field.removeMonster(tribLoc);
        sendMonsterAndMaterialsToGY(player, overlays, tributedCard);
    }

    // Place the summoned monster
    ZoneLocation dest = {ZoneType::MAIN_MONSTER, playerIdx, targetMMZ};
    bool placed = field.placeMonster(playerIdx, dest, card, position, currentTurn);
    if (!placed) {
        return {false, "Failed to place monster on field."};
    }

    // Remove card from hand & use normal summon
    player.removeCardFromHand(card);
    player.useNormalSummon();

    std::string actionStr = (position == BattlePosition::FACEDOWN_DEFENSE) ? "Set" : "Normal Summoned";
    return {true, actionStr + " " + card->getName() + " to Main Monster Zone " + std::to_string(targetMMZ + 1) + "!"};
}

SummonResult SummonEngine::performFusionSummon(Player& player, Field& field, int playerIdx,
                                               std::shared_ptr<MonsterCard> fusionMonster,
                                               ZoneLocation targetZone,
                                               BattlePosition position,
                                               const std::vector<std::shared_ptr<Card>>& handMaterials,
                                               const std::vector<ZoneLocation>& fieldMaterials,
                                               int currentTurn) {
    if (!fusionMonster || fusionMonster->getCategory() != MonsterCategory::FUSION) {
        return {false, "The selected card is not a Fusion Monster."};
    }

    size_t totalMats = handMaterials.size() + fieldMaterials.size();
    if (totalMats < 2) {
        return {false, "Fusion Summon requires at least 2 materials."};
    }
    if (hasDuplicates(fieldMaterials)) {
        return {false, "The same field monster was selected twice."};
    }

    // Hand materials must really be in hand, once each
    const auto& hand = player.getHand();
    for (size_t i = 0; i < handMaterials.size(); ++i) {
        if (std::find(hand.begin(), hand.end(), handMaterials[i]) == hand.end()) {
            return {false, "A selected hand material is not in your hand."};
        }
        for (size_t j = i + 1; j < handMaterials.size(); ++j) {
            if (handMaterials[i] == handMaterials[j]) return {false, "The same hand card was selected twice."};
        }
    }

    // Field materials must be face-up monsters
    for (const auto& fLoc : fieldMaterials) {
        const MonsterSlot* slot = field.getMonsterSlot(fLoc);
        if (!slot || slot->isEmpty()) {
            return {false, "Field material zone is invalid or empty."};
        }
        if (slot->getPosition() == BattlePosition::FACEDOWN_DEFENSE) {
            return {false, "Face-down monsters cannot be used as Fusion Material."};
        }
    }

    // Validate target zone BEFORE touching anything (MR5: any empty MMZ or usable EMZ, incl. zones the materials vacate)
    if (!contains(getZonesAfterRemoval(field, playerIdx, MonsterCategory::FUSION, fieldMaterials), targetZone)) {
        return {false, "Target zone is not a valid destination for Fusion Summon under Master Rule 5."};
    }

    // Send field materials to Graveyard
    for (const auto& fLoc : fieldMaterials) {
        std::vector<std::shared_ptr<Card>> overlays = field.getMonsterSlot(fLoc)->getOverlayMaterials();
        auto mat = field.removeMonster(fLoc);
        sendMonsterAndMaterialsToGY(player, overlays, mat);
    }

    // Send hand materials to Graveyard
    for (const auto& hMat : handMaterials) {
        player.removeCardFromHand(hMat);
        player.sendToGraveyard(hMat);
    }

    bool placed = field.placeMonster(playerIdx, targetZone, fusionMonster, position, currentTurn);
    if (!placed) {
        return {false, "Failed to place Fusion Monster on field."};
    }

    player.removeFromExtraDeck(fusionMonster);
    return {true, "Fusion Summoned " + fusionMonster->getName() + "!"};
}

bool SummonEngine::canSynchroSummon(const Field& field, int playerIdx,
                                    const MonsterCard& synchroMonster,
                                    ZoneLocation tunerLoc,
                                    const std::vector<ZoneLocation>& nonTunerLocs) {
    (void)playerIdx;
    if (synchroMonster.getCategory() != MonsterCategory::SYNCHRO) return false;
    if (nonTunerLocs.empty()) return false;

    // Check Tuner
    const MonsterSlot* tSlot = field.getMonsterSlot(tunerLoc);
    if (!tSlot || tSlot->isEmpty()) return false;
    auto tunerCard = tSlot->getCard();
    if (!tunerCard->isTuner() || tSlot->getPosition() == BattlePosition::FACEDOWN_DEFENSE) return false;

    int totalLevel = tunerCard->getLevel();

    // Check Non-Tuners
    for (const auto& ntLoc : nonTunerLocs) {
        if (ntLoc == tunerLoc) return false; // Tuner cannot be non-tuner
        const MonsterSlot* ntSlot = field.getMonsterSlot(ntLoc);
        if (!ntSlot || ntSlot->isEmpty()) return false;
        auto ntCard = ntSlot->getCard();
        if (ntCard->isTuner() || ntSlot->getPosition() == BattlePosition::FACEDOWN_DEFENSE) return false;
        if (ntCard->getCategory() == MonsterCategory::XYZ || ntCard->getCategory() == MonsterCategory::LINK) return false;

        totalLevel += ntCard->getLevel();
    }

    return totalLevel == synchroMonster.getLevel();
}

SummonResult SummonEngine::performSynchroSummon(Player& player, Field& field, int playerIdx,
                                                std::shared_ptr<MonsterCard> synchroMonster,
                                                ZoneLocation targetZone,
                                                BattlePosition position,
                                                ZoneLocation tunerLoc,
                                                const std::vector<ZoneLocation>& nonTunerLocs,
                                                int currentTurn) {
    if (!canSynchroSummon(field, playerIdx, *synchroMonster, tunerLoc, nonTunerLocs)) {
        return {false, "Synchro materials are invalid or levels do not equal " + std::to_string(synchroMonster->getLevel()) + "."};
    }

    std::vector<ZoneLocation> removed = nonTunerLocs;
    removed.push_back(tunerLoc);
    if (hasDuplicates(removed)) {
        return {false, "The same monster was selected twice."};
    }
    if (!contains(getZonesAfterRemoval(field, playerIdx, MonsterCategory::SYNCHRO, removed), targetZone)) {
        return {false, "Target zone is not a valid destination under Master Rule 5."};
    }

    // Send Tuner, then Non-Tuners to GY
    for (const auto& loc : removed) {
        std::vector<std::shared_ptr<Card>> overlays = field.getMonsterSlot(loc)->getOverlayMaterials();
        auto mat = field.removeMonster(loc);
        sendMonsterAndMaterialsToGY(player, overlays, mat);
    }

    bool placed = field.placeMonster(playerIdx, targetZone, synchroMonster, position, currentTurn);
    if (!placed) {
        return {false, "Failed to place Synchro Monster."};
    }

    player.removeFromExtraDeck(synchroMonster);
    return {true, "Synchro Summoned " + synchroMonster->getName() + " (Level " + std::to_string(synchroMonster->getLevel()) + ")!"};
}

bool SummonEngine::canXyzSummon(const Field& field, int playerIdx,
                                const MonsterCard& xyzMonster,
                                const std::vector<ZoneLocation>& materialLocs) {
    (void)playerIdx;
    if (xyzMonster.getCategory() != MonsterCategory::XYZ) return false;
    if (materialLocs.size() < 2) return false;

    int reqRank = xyzMonster.getRank();
    for (const auto& mLoc : materialLocs) {
        const MonsterSlot* slot = field.getMonsterSlot(mLoc);
        if (!slot || slot->isEmpty()) return false;
        if (slot->getPosition() == BattlePosition::FACEDOWN_DEFENSE) return false;
        auto mCard = slot->getCard();
        if (mCard->getCategory() == MonsterCategory::XYZ || mCard->getCategory() == MonsterCategory::LINK) return false;
        if (mCard->getLevel() != reqRank) return false;
    }

    return true;
}

SummonResult SummonEngine::performXyzSummon(Player& player, Field& field, int playerIdx,
                                            std::shared_ptr<MonsterCard> xyzMonster,
                                            ZoneLocation targetZone,
                                            BattlePosition position,
                                            const std::vector<ZoneLocation>& materialLocs,
                                            int currentTurn) {
    if (!canXyzSummon(field, playerIdx, *xyzMonster, materialLocs)) {
        return {false, "Xyz materials are invalid or levels do not match Rank " + std::to_string(xyzMonster->getRank()) + "."};
    }

    if (hasDuplicates(materialLocs)) {
        return {false, "The same monster was selected twice."};
    }
    if (!contains(getZonesAfterRemoval(field, playerIdx, MonsterCategory::XYZ, materialLocs), targetZone)) {
        return {false, "Target zone is not a valid destination for Xyz Summon."};
    }

    std::vector<std::shared_ptr<Card>> overlayMaterials;
    for (const auto& mLoc : materialLocs) {
        // (Xyz monsters cannot be Xyz materials, so there are no nested overlays to worry about)
        overlayMaterials.push_back(field.removeMonster(mLoc));
    }

    bool placed = field.placeMonster(playerIdx, targetZone, xyzMonster, position, currentTurn, overlayMaterials);
    if (!placed) {
        return {false, "Failed to place Xyz Monster."};
    }

    player.removeFromExtraDeck(xyzMonster);
    for (const auto& m : overlayMaterials) m->setLocation(CardLocation(LocationType::XYZ_MATERIAL, playerIdx, targetZone.index));
    return {true, "Xyz Summoned Rank " + std::to_string(xyzMonster->getRank()) + " " + xyzMonster->getName() +
                  " with " + std::to_string(overlayMaterials.size()) + " Overlay Materials!"};
}

bool SummonEngine::canLinkSummon(const Field& field, int playerIdx,
                                 const MonsterCard& linkMonster,
                                 const std::vector<ZoneLocation>& materialLocs,
                                 ZoneLocation targetZone) {
    (void)playerIdx;
    (void)targetZone;
    if (linkMonster.getCategory() != MonsterCategory::LINK) return false;
    if (materialLocs.empty()) return false;
    if (hasDuplicates(materialLocs)) return false;

    // Calculate total Link material value
    int totalLinkValue = 0;
    for (const auto& mLoc : materialLocs) {
        const MonsterSlot* slot = field.getMonsterSlot(mLoc);
        if (!slot || slot->isEmpty()) return false;
        if (slot->getPosition() == BattlePosition::FACEDOWN_DEFENSE) return false;
        auto mCard = slot->getCard();
        // A Link monster can count as 1 or its Link Rating
        if (mCard->getCategory() == MonsterCategory::LINK) {
            totalLinkValue += mCard->getLinkRating();
        } else {
            totalLinkValue += 1;
        }
    }

    if (totalLinkValue != linkMonster.getLinkRating() &&
        static_cast<int>(materialLocs.size()) != linkMonster.getLinkRating()) {
        return false;
    }

    return true;
}

SummonResult SummonEngine::performLinkSummon(Player& player, Field& field, int playerIdx,
                                             std::shared_ptr<MonsterCard> linkMonster,
                                             ZoneLocation targetZone,
                                             const std::vector<ZoneLocation>& materialLocs,
                                             int currentTurn) {
    if (!canLinkSummon(field, playerIdx, *linkMonster, materialLocs, targetZone)) {
        return {false, "Materials do not satisfy LINK-" + std::to_string(linkMonster->getLinkRating()) + " requirement."};
    }

    // Link Summon zones depend on which Link arrows survive once the materials are gone
    if (!contains(getZonesAfterRemoval(field, playerIdx, MonsterCategory::LINK, materialLocs), targetZone)) {
        return {false, "Under Master Rule 5, Link Monsters must be summoned to an Extra Monster Zone or a zone pointed to by a Link Arrow!"};
    }

    // Send materials to Graveyard
    for (const auto& mLoc : materialLocs) {
        std::vector<std::shared_ptr<Card>> overlays = field.getMonsterSlot(mLoc)->getOverlayMaterials();
        auto card = field.removeMonster(mLoc);
        sendMonsterAndMaterialsToGY(player, overlays, card);
    }

    // Link monsters are ALWAYS summoned in Face-up Attack position
    bool placed = field.placeMonster(playerIdx, targetZone, linkMonster, BattlePosition::FACEUP_ATTACK, currentTurn);
    if (!placed) {
        return {false, "Failed to place Link Monster."};
    }

    player.removeFromExtraDeck(linkMonster);
    return {true, "Link Summoned LINK-" + std::to_string(linkMonster->getLinkRating()) + " " + linkMonster->getName() +
                  " " + linkMonster->getLinkArrowsString() + "!"};
}

SummonResult SummonEngine::changeBattlePosition(Player& player, Field& field, int playerIdx,
                                                ZoneLocation loc, BattlePosition newPos,
                                                int currentTurn) {
    (void)player;
    (void)playerIdx;
    MonsterSlot* slot = field.getMonsterSlot(loc);
    if (!slot || slot->isEmpty()) {
        return {false, "Selected zone is empty."};
    }

    if (slot->getTurnSummoned() == currentTurn) {
        return {false, "Cannot change battle position on the turn the monster was summoned."};
    }

    if (slot->hasAttackedThisTurn()) {
        return {false, "A monster that attacked this turn cannot change its battle position."};
    }

    if (slot->hasChangedPositionThisTurn()) {
        return {false, "This monster has already changed its battle position this turn."};
    }

    BattlePosition oldPos = slot->getPosition();
    if (oldPos == newPos) {
        return {false, "The monster is already in that position."};
    }
    if (oldPos == BattlePosition::FACEDOWN_DEFENSE && newPos != BattlePosition::FACEUP_ATTACK) {
        return {false, "A face-down monster can only be Flip Summoned (to Face-up Attack Position)."};
    }
    if (newPos == BattlePosition::FACEDOWN_DEFENSE) {
        return {false, "A monster cannot be turned face-down by changing position."};
    }
    bool changed = slot->changePosition(newPos);
    if (!changed) {
        return {false, "Invalid position change (e.g. Link monsters cannot be in Defense position)."};
    }

    std::string msg = slot->getCard()->getName() + " changed position to ";
    if (newPos == BattlePosition::FACEUP_ATTACK) {
        if (oldPos == BattlePosition::FACEDOWN_DEFENSE) {
            msg = "Flip Summoned " + slot->getCard()->getName() + " to Attack Position!";
        } else {
            msg += "Face-up Attack!";
        }
    } else if (newPos == BattlePosition::FACEUP_DEFENSE) {
        msg += "Face-up Defense!";
    }
    return {true, msg};
}

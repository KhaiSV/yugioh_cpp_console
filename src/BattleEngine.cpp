#include "BattleEngine.h"
#include <iostream>
#include <sstream>

bool BattleEngine::canBattlePhase(int currentTurn) {
    return currentTurn > 1; // Master Rule 5: Turn 1 player cannot conduct Battle Phase
}

std::vector<ZoneLocation> BattleEngine::getEligibleAttackers(const Field& field, int playerIdx, int currentTurn) {
    std::vector<ZoneLocation> attackers;
    if (!canBattlePhase(currentTurn)) return attackers;

    // Check Main Monster Zones
    for (int i = 0; i < 5; ++i) {
        const MonsterSlot* slot = field.getMMZSlot(playerIdx, i);
        if (slot && !slot->isEmpty()) {
            if (slot->getPosition() == BattlePosition::FACEUP_ATTACK && !slot->hasAttackedThisTurn()) {
                attackers.push_back({ZoneType::MAIN_MONSTER, playerIdx, i});
            }
        }
    }

    // Check Extra Monster Zones
    for (int e = 0; e < 2; ++e) {
        if (field.getEMZController(e) == playerIdx) {
            const MonsterSlot* slot = field.getEMZSlot(e);
            if (slot && !slot->isEmpty()) {
                if (slot->getPosition() == BattlePosition::FACEUP_ATTACK && !slot->hasAttackedThisTurn()) {
                    attackers.push_back({ZoneType::EXTRA_MONSTER, playerIdx, e});
                }
            }
        }
    }

    return attackers;
}

std::vector<ZoneLocation> BattleEngine::getValidAttackTargets(const Field& field, int opponentIdx) {
    std::vector<ZoneLocation> targets;

    // Check Opponent Main Monster Zones
    for (int i = 0; i < 5; ++i) {
        const MonsterSlot* slot = field.getMMZSlot(opponentIdx, i);
        if (slot && !slot->isEmpty()) {
            targets.push_back({ZoneType::MAIN_MONSTER, opponentIdx, i});
        }
    }

    // Check Opponent Extra Monster Zones
    for (int e = 0; e < 2; ++e) {
        if (field.getEMZController(e) == opponentIdx) {
            const MonsterSlot* slot = field.getEMZSlot(e);
            if (slot && !slot->isEmpty()) {
                targets.push_back({ZoneType::EXTRA_MONSTER, opponentIdx, e});
            }
        }
    }

    return targets;
}

bool BattleEngine::canDirectAttack(const Field& field, int opponentIdx) {
    return getValidAttackTargets(field, opponentIdx).empty();
}

BattleResult BattleEngine::executeAttack(std::array<Player*, 2> players, Field& field,
                                        int attackingPlayerIdx,
                                        const ZoneLocation& attackerLoc,
                                        const ZoneLocation& defenderLoc,
                                        bool isDirectAttack) {
    int oppIdx = 1 - attackingPlayerIdx;
    MonsterSlot* attackerSlot = field.getMonsterSlot(attackerLoc);

    if (!attackerSlot || attackerSlot->isEmpty()) {
        return {false, "Attacking slot is empty or invalid.", BattleOutcome::INVALID_ATTACK, 0, -1, false, false, false, -1};
    }

    if (attackerSlot->getPosition() != BattlePosition::FACEUP_ATTACK) {
        return {false, "Monster must be in Face-up Attack position to declare an attack.", BattleOutcome::INVALID_ATTACK, 0, -1, false, false, false, -1};
    }

    if (attackerSlot->hasAttackedThisTurn()) {
        return {false, "This monster has already declared an attack this turn.", BattleOutcome::INVALID_ATTACK, 0, -1, false, false, false, -1};
    }

    auto attackerCard = attackerSlot->getCard();
    int atkA = attackerCard->getAtk();

    // CASE 1: Direct Attack
    if (isDirectAttack) {
        if (!canDirectAttack(field, oppIdx)) {
            return {false, "Cannot attack directly while opponent controls monsters on the field.", BattleOutcome::INVALID_ATTACK, 0, -1, false, false, false, -1};
        }

        players[oppIdx]->modifyLP(-atkA);
        attackerSlot->setAttacked(true);

        std::stringstream ss;
        ss << attackerCard->getName() << " attacks directly for " << atkA << " damage!";

        bool gameEnded = (players[oppIdx]->getLP() <= 0);
        int winner = gameEnded ? attackingPlayerIdx : -1;
        if (gameEnded) {
            ss << " " << players[oppIdx]->getName() << "'s LP reached 0! " << players[attackingPlayerIdx]->getName() << " WINS!";
        }

        return {true, ss.str(), BattleOutcome::DIRECT_ATTACK_HIT, atkA, oppIdx, false, false, gameEnded, winner};
    }

    // CASE 2: Attack against a Monster
    MonsterSlot* defenderSlot = field.getMonsterSlot(defenderLoc);
    if (!defenderSlot || defenderSlot->isEmpty()) {
        return {false, "Target defender monster does not exist or zone is empty.", BattleOutcome::INVALID_ATTACK, 0, -1, false, false, false, -1};
    }

    auto defenderCard = defenderSlot->getCard();
    std::stringstream log;

    // Flip Step: if defender was face-down defense, flip it face-up!
    if (defenderSlot->getPosition() == BattlePosition::FACEDOWN_DEFENSE) {
        defenderSlot->changePosition(BattlePosition::FACEUP_DEFENSE);
        log << "[DAMAGE STEP] " << defenderCard->getName() << " was flipped to Face-up Defense! ";
    }

    BattlePosition defPos = defenderSlot->getPosition();

    // 2A: Defender in Attack Position (ATK vs ATK)
    if (defPos == BattlePosition::FACEUP_ATTACK) {
        int defA = defenderCard->getAtk();
        log << attackerCard->getName() << " (ATK " << atkA << ") attacks "
            << defenderCard->getName() << " (ATK " << defA << "). ";

        if (atkA > defA) {
            int damage = atkA - defA;
            players[oppIdx]->modifyLP(-damage);
            CardMovementManager::sendToGraveyard(players, field, defenderCard);
            attackerSlot->setAttacked(true);

            log << defenderCard->getName() << " was destroyed! "
                << players[oppIdx]->getName() << " takes " << damage << " battle damage.";

            bool gameEnded = (players[oppIdx]->getLP() <= 0);
            int winner = gameEnded ? attackingPlayerIdx : -1;
            if (gameEnded) log << " " << players[oppIdx]->getName() << " is defeated!";

            return {true, log.str(), BattleOutcome::ATTACKER_WON, damage, oppIdx, false, true, gameEnded, winner};
        } else if (atkA < defA) {
            int damage = defA - atkA;
            players[attackingPlayerIdx]->modifyLP(-damage);
            CardMovementManager::sendToGraveyard(players, field, attackerCard);

            log << attackerCard->getName() << " was destroyed! "
                << players[attackingPlayerIdx]->getName() << " takes " << damage << " battle damage.";

            bool gameEnded = (players[attackingPlayerIdx]->getLP() <= 0);
            int winner = gameEnded ? oppIdx : -1;
            if (gameEnded) log << " " << players[attackingPlayerIdx]->getName() << " is defeated!";

            return {true, log.str(), BattleOutcome::DEFENDER_WON, damage, attackingPlayerIdx, true, false, gameEnded, winner};
        } else {
            // Equal ATK: Mutual Destruction, 0 damage
            CardMovementManager::sendToGraveyard(players, field, attackerCard);
            CardMovementManager::sendToGraveyard(players, field, defenderCard);

            log << "Both monsters had equal ATK! Both " << attackerCard->getName()
                << " and " << defenderCard->getName() << " were destroyed! (0 battle damage).";

            return {true, log.str(), BattleOutcome::MUTUAL_DESTRUCTION, 0, -1, true, true, false, -1};
        }
    }
    // 2B: Defender in Defense Position (ATK vs DEF)
    else {
        int defD = defenderCard->getDef();
        log << attackerCard->getName() << " (ATK " << atkA << ") attacks "
            << defenderCard->getName() << " (DEF " << defD << "). ";

        if (atkA > defD) {
            CardMovementManager::sendToGraveyard(players, field, defenderCard);
            attackerSlot->setAttacked(true);

            log << defenderCard->getName() << " was destroyed in battle! (No battle damage).";
            return {true, log.str(), BattleOutcome::DEFENDER_DESTROYED_NO_DAMAGE, 0, -1, false, true, false, -1};
        } else if (atkA == defD) {
            attackerSlot->setAttacked(true);
            log << "Neither monster was destroyed. (No battle damage).";
            return {true, log.str(), BattleOutcome::NO_DESTRUCTION, 0, -1, false, false, false, -1};
        } else {
            // atkA < defD: Reflected Damage to Attacking Player!
            int damage = defD - atkA;
            players[attackingPlayerIdx]->modifyLP(-damage);
            attackerSlot->setAttacked(true);

            log << "Attack was repelled! Neither monster was destroyed. "
                << players[attackingPlayerIdx]->getName() << " takes " << damage << " reflected damage!";

            bool gameEnded = (players[attackingPlayerIdx]->getLP() <= 0);
            int winner = gameEnded ? oppIdx : -1;
            if (gameEnded) log << " " << players[attackingPlayerIdx]->getName() << " is defeated!";

            return {true, log.str(), BattleOutcome::NO_DESTRUCTION, damage, attackingPlayerIdx, false, false, gameEnded, winner};
        }
    }
}

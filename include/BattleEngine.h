#pragma once
#include "Card.h"
#include "Player.h"
#include "Field.h"
#include "MonsterCard.h"
#include "CardMovementManager.h"
#include <vector>
#include <string>
#include <array>

enum class BattleOutcome {
    ATTACKER_WON,
    DEFENDER_WON,
    MUTUAL_DESTRUCTION,
    DEFENDER_DESTROYED_NO_DAMAGE,
    NO_DESTRUCTION,
    DIRECT_ATTACK_HIT,
    INVALID_ATTACK
};

struct BattleResult {
    bool success;
    std::string message;
    BattleOutcome outcome;
    int damageDealt;
    int damageReceiverIdx; // 0 or 1, -1 if no damage
    bool attackerDestroyed;
    bool defenderDestroyed;
    bool gameEnded;
    int winnerPlayerIdx;   // 0 or 1, -1 if ongoing
};

// [Design pattern] Stateless service / rule engine (all static): attack eligibility, targets and damage calculation.
class BattleEngine {
public:
    static bool canBattlePhase(int currentTurn);
    static std::vector<ZoneLocation> getEligibleAttackers(const Field& field, int playerIdx, int currentTurn);
    static std::vector<ZoneLocation> getValidAttackTargets(const Field& field, int opponentIdx);
    static bool canDirectAttack(const Field& field, int opponentIdx);

    static BattleResult executeAttack(std::array<Player*, 2> players, Field& field,
                                     int attackingPlayerIdx,
                                     const ZoneLocation& attackerLoc,
                                     const ZoneLocation& defenderLoc,
                                     bool isDirectAttack);
};

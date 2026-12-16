#include <iostream>
#include <cassert>
#include "MonsterCard.h"
#include "Player.h"
#include "Field.h"
#include "BattleEngine.h"
#include "CardMovementManager.h"

void testTurn1AndAttackValidation() {
    std::cout << "[TEST] 1. Testing Turn 1 Restriction & Position Validation...\n";
    Player p1("Yugi");
    Player p2("Kaiba");
    Field field;
    std::array<Player*, 2> players = {&p1, &p2};

    auto celtic = std::make_shared<MonsterCard>("Celtic Guardian", "Warrior", 4, 1400, 1200, Attribute::EARTH, MonsterCategory::NORMAL, false, 0, 0, 0, 0);
    CardMovementManager::moveCard(players, field, celtic, {LocationType::MAIN_MONSTER_ZONE, 0, 0});

    // 1. In Turn 1, Battle Phase is not allowed
    assert(!BattleEngine::canBattlePhase(1));
    auto attackersT1 = BattleEngine::getEligibleAttackers(field, 0, 1);
    assert(attackersT1.empty());

    // In Turn 2, Battle Phase is allowed
    assert(BattleEngine::canBattlePhase(2));
    auto attackersT2 = BattleEngine::getEligibleAttackers(field, 0, 2);
    assert(attackersT2.size() == 1);

    // Defense position monsters cannot attack
    field.getMMZSlot(0, 0)->changePosition(BattlePosition::FACEUP_DEFENSE);
    auto attackersDef = BattleEngine::getEligibleAttackers(field, 0, 2);
    assert(attackersDef.empty());

    std::cout << "  -> Turn 1 restriction and attack eligibility tests passed!\n";
}

void testAtkVsAtkScenarios() {
    std::cout << "[TEST] 2. Testing ATK vs ATK (Win, Lose, Mutual Destruction)...\n";
    Player p1("Yugi");
    Player p2("Kaiba");
    Field field;
    std::array<Player*, 2> players = {&p1, &p2};

    // Yugi controls Dark Magician (ATK 2500)
    auto dm = std::make_shared<MonsterCard>("Dark Magician", "Spellcaster", 7, 2500, 2100, Attribute::DARK, MonsterCategory::NORMAL, false, 0, 0, 0, 0);
    // Kaiba controls Alexandrite Dragon (ATK 2000)
    auto alex = std::make_shared<MonsterCard>("Alexandrite Dragon", "Dragon", 4, 2000, 100, Attribute::LIGHT, MonsterCategory::NORMAL, false, 0, 0, 0, 1);

    CardMovementManager::moveCard(players, field, dm, {LocationType::MAIN_MONSTER_ZONE, 0, 2});
    CardMovementManager::moveCard(players, field, alex, {LocationType::MAIN_MONSTER_ZONE, 1, 2});

    ZoneLocation dmLoc = {ZoneType::MAIN_MONSTER, 0, 2};
    ZoneLocation alexLoc = {ZoneType::MAIN_MONSTER, 1, 2};

    // Dark Magician (2500) attacks Alexandrite Dragon (2000)
    // Damage: 2500 - 2000 = 500 to Kaiba. Alexandrite Dragon destroyed!
    auto res1 = BattleEngine::executeAttack(players, field, 0, dmLoc, alexLoc, false);
    assert(res1.success);
    assert(res1.outcome == BattleOutcome::ATTACKER_WON);
    assert(res1.damageDealt == 500);
    assert(p2.getLP() == 7500);
    assert(p2.getGraveyardCount() == 1); // Alexandrite in GY
    assert(field.isMMZEmpty(1, 2));      // Kaiba's zone is empty
    assert(!field.isMMZEmpty(0, 2));     // Dark Magician survived
    assert(field.getMMZSlot(0, 2)->hasAttackedThisTurn());

    // Dark Magician cannot attack again in the same turn
    auto resRepeat = BattleEngine::executeAttack(players, field, 0, dmLoc, alexLoc, true);
    assert(!resRepeat.success);

    // Mutual Destruction test: Two Celtic Guardians (1400 vs 1400)
    auto cg1 = std::make_shared<MonsterCard>("Celtic Guardian 1", "Warrior", 4, 1400, 1200, Attribute::EARTH, MonsterCategory::NORMAL, false, 0, 0, 0, 0);
    auto cg2 = std::make_shared<MonsterCard>("Celtic Guardian 2", "Warrior", 4, 1400, 1200, Attribute::EARTH, MonsterCategory::NORMAL, false, 0, 0, 0, 1);
    CardMovementManager::moveCard(players, field, cg1, {LocationType::MAIN_MONSTER_ZONE, 0, 0});
    CardMovementManager::moveCard(players, field, cg2, {LocationType::MAIN_MONSTER_ZONE, 1, 0});

    auto resMutual = BattleEngine::executeAttack(players, field, 0, {ZoneType::MAIN_MONSTER, 0, 0}, {ZoneType::MAIN_MONSTER, 1, 0}, false);
    assert(resMutual.success);
    assert(resMutual.outcome == BattleOutcome::MUTUAL_DESTRUCTION);
    assert(resMutual.attackerDestroyed && resMutual.defenderDestroyed);
    assert(field.isMMZEmpty(0, 0));
    assert(field.isMMZEmpty(1, 0));

    std::cout << "  -> ATK vs ATK scenarios passed!\n";
}

void testAtkVsDefScenarios() {
    std::cout << "[TEST] 3. Testing ATK vs DEF (Face-up & Face-down with Reflected Damage)...\n";
    Player p1("Yugi");
    Player p2("Kaiba");
    Field field;
    std::array<Player*, 2> players = {&p1, &p2};

    // Yugi controls Celtic Guardian (ATK 1400)
    auto cg = std::make_shared<MonsterCard>("Celtic Guardian", "Warrior", 4, 1400, 1200, Attribute::EARTH, MonsterCategory::NORMAL, false, 0, 0, 0, 0);
    // Kaiba controls Face-down Set monster: Mystical Elf (DEF 2000)
    auto elf = std::make_shared<MonsterCard>("Mystical Elf", "Spellcaster", 4, 800, 2000, Attribute::LIGHT, MonsterCategory::NORMAL, false, 0, 0, 0, 1);

    CardMovementManager::moveCard(players, field, cg, {LocationType::MAIN_MONSTER_ZONE, 0, 1});
    CardMovementManager::moveCard(players, field, elf, {LocationType::MAIN_MONSTER_ZONE, 1, 1},
                                  DeckPlacement::SHUFFLE, BattlePosition::FACEDOWN_DEFENSE, true);

    ZoneLocation cgLoc = {ZoneType::MAIN_MONSTER, 0, 1};
    ZoneLocation elfLoc = {ZoneType::MAIN_MONSTER, 1, 1};

    assert(field.getMMZSlot(1, 1)->getPosition() == BattlePosition::FACEDOWN_DEFENSE);

    // Celtic Guardian (1400) attacks face-down Mystical Elf (2000 DEF)
    // Mystical Elf is flipped face-up in Damage Step!
    // ATK 1400 < DEF 2000 -> Reflected Damage = 600 to Yugi (P1)! Neither destroyed.
    auto resFlip = BattleEngine::executeAttack(players, field, 0, cgLoc, elfLoc, false);
    assert(resFlip.success);
    assert(resFlip.outcome == BattleOutcome::NO_DESTRUCTION);
    assert(resFlip.damageDealt == 600);
    assert(resFlip.damageReceiverIdx == 0); // Yugi takes damage
    assert(p1.getLP() == 7400);
    assert(field.getMMZSlot(1, 1)->getPosition() == BattlePosition::FACEUP_DEFENSE); // Flipped face-up!
    assert(!field.isMMZEmpty(0, 1));
    assert(!field.isMMZEmpty(1, 1));

    // Next: Summon Summoned Skull (ATK 2500) to destroy Mystical Elf (DEF 2000)
    auto skull = std::make_shared<MonsterCard>("Summoned Skull", "Fiend", 6, 2500, 1200, Attribute::DARK, MonsterCategory::NORMAL, false, 0, 0, 0, 0);
    CardMovementManager::moveCard(players, field, skull, {LocationType::MAIN_MONSTER_ZONE, 0, 3});
    ZoneLocation skullLoc = {ZoneType::MAIN_MONSTER, 0, 3};

    auto resDestroy = BattleEngine::executeAttack(players, field, 0, skullLoc, elfLoc, false);
    assert(resDestroy.success);
    assert(resDestroy.outcome == BattleOutcome::DEFENDER_DESTROYED_NO_DAMAGE);
    assert(resDestroy.damageDealt == 0); // 0 damage when destroying Defense position monster
    assert(field.isMMZEmpty(1, 1));     // Mystical Elf destroyed
    assert(p2.getGraveyardCount() == 1);

    std::cout << "  -> ATK vs DEF and Flip Step tests passed!\n";
}

void testDirectAttackAndVictory() {
    std::cout << "[TEST] 4. Testing Direct Attack & Win/Loss Condition...\n";
    Player p1("Yugi");
    Player p2("Kaiba");
    Field field;
    std::array<Player*, 2> players = {&p1, &p2};

    // Kaiba has 0 monsters. Yugi controls Blue-Eyes White Dragon (ATK 3000)
    auto blueEyes = std::make_shared<MonsterCard>("Blue-Eyes White Dragon", "Dragon", 8, 3000, 2500, Attribute::LIGHT, MonsterCategory::NORMAL, false, 0, 0, 0, 0);
    CardMovementManager::moveCard(players, field, blueEyes, {LocationType::MAIN_MONSTER_ZONE, 0, 2});
    ZoneLocation beLoc = {ZoneType::MAIN_MONSTER, 0, 2};

    assert(BattleEngine::canDirectAttack(field, 1) == true);

    // Direct Attack 1: 3000 damage
    auto da1 = BattleEngine::executeAttack(players, field, 0, beLoc, {}, true);
    assert(da1.success);
    assert(da1.damageDealt == 3000);
    assert(p2.getLP() == 5000);
    assert(!da1.gameEnded);

    // Reset turn and attack again
    field.resetTurnFlags();
    auto da2 = BattleEngine::executeAttack(players, field, 0, beLoc, {}, true);
    assert(da2.success);
    assert(p2.getLP() == 2000);
    assert(!da2.gameEnded);

    // Reset turn and final attack: 3000 damage reduces Kaiba's LP to 0 (actually -1000) -> Game Over!
    field.resetTurnFlags();
    auto da3 = BattleEngine::executeAttack(players, field, 0, beLoc, {}, true);
    assert(da3.success);
    assert(p2.getLP() <= 0);
    assert(da3.gameEnded == true);
    assert(da3.winnerPlayerIdx == 0); // Yugi wins!

    std::cout << "  -> Direct Attack & Victory tests passed!\n";
}

int main() {
    testTurn1AndAttackValidation();
    testAtkVsAtkScenarios();
    testAtkVsDefScenarios();
    testDirectAttackAndVictory();

    std::cout << "\n============================================\n";
    std::cout << "ALL BATTLE PHASE TESTS PASSED!\n";
    std::cout << "============================================\n";
    return 0;
}

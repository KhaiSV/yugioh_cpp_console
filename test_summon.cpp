#include <iostream>
#include <cassert>
#include "MonsterCard.h"
#include "Player.h"
#include "Field.h"
#include "SummonEngine.h"

void testNormalAndTributeSummon() {
    std::cout << "[TEST] Running Normal & Tribute Summon Tests...\n";
    Player p1("Yugi");
    Field field;

    auto kuriboh = std::make_shared<MonsterCard>("Kuriboh", "Cute ball", 1, 300, 200, Attribute::DARK);
    auto celtic = std::make_shared<MonsterCard>("Celtic Guardian", "Warrior", 4, 1400, 1200, Attribute::EARTH);
    auto darkMagician = std::make_shared<MonsterCard>("Dark Magician", "Ultimate wizard", 7, 2500, 2100, Attribute::DARK);

    p1.addCardToDeck(kuriboh);
    p1.addCardToDeck(celtic);
    p1.addCardToDeck(darkMagician);
    p1.draw(3);

    // 1. Normal summon Level 4 (Celtic Guardian) to MMZ 0
    auto res1 = SummonEngine::performNormalSummon(p1, field, 0, celtic, 0, BattlePosition::FACEUP_ATTACK, {}, 1);
    assert(res1.success);
    assert(field.isMMZEmpty(0, 0) == false);
    assert(p1.getNormalSummonsLeft() == 0);

    // 2. Cannot normal summon again in the same turn
    auto res2 = SummonEngine::performNormalSummon(p1, field, 0, kuriboh, 1, BattlePosition::FACEUP_ATTACK, {}, 1);
    assert(!res2.success);

    // New Turn: reset normal summon
    p1.resetNormalSummons(1);

    // 3. Set Kuriboh in MMZ 1 (Face-down Defense)
    auto res3 = SummonEngine::performNormalSummon(p1, field, 0, kuriboh, 1, BattlePosition::FACEDOWN_DEFENSE, {}, 2);
    assert(res3.success);
    assert(field.getMMZSlot(0, 1)->getPosition() == BattlePosition::FACEDOWN_DEFENSE);

    // New Turn: Tribute Summon Dark Magician (Level 7 requires 2 tributes)
    p1.resetNormalSummons(1);
    std::vector<ZoneLocation> tribs = {
        {ZoneType::MAIN_MONSTER, 0, 0},
        {ZoneType::MAIN_MONSTER, 0, 1}
    };
    auto res4 = SummonEngine::performNormalSummon(p1, field, 0, darkMagician, 2, BattlePosition::FACEUP_ATTACK, tribs, 3);
    assert(res4.success);
    assert(field.isMMZEmpty(0, 0) == true);
    assert(field.isMMZEmpty(0, 1) == true);
    assert(field.isMMZEmpty(0, 2) == false);
    assert(field.getMMZSlot(0, 2)->getCard()->getName() == "Dark Magician");
    assert(p1.getGraveyardCount() == 2); // 2 tributed monsters in GY

    std::cout << "  -> Normal & Tribute Summon Tests Passed!\n";
}

void testSynchroAndXyzSummon() {
    std::cout << "[TEST] Running Synchro & Xyz Summon Tests...\n";
    Player p1("Yusei");
    Field field;

    // Synchro Test: Junk Synchron (Level 3 Tuner) + Celtic Guardian (Level 4) -> Total 7 != 8 (Fail)
    // + Kuriboh (Level 1) -> Total 3 + 4 + 1 = 8 (Pass Stardust Dragon)
    auto tuner = std::make_shared<MonsterCard>("Junk Synchron", "Tuner", 3, 1300, 500, Attribute::DARK, MonsterCategory::EFFECT, true);
    auto mat1 = std::make_shared<MonsterCard>("Celtic Guardian", "Warrior", 4, 1400, 1200, Attribute::EARTH);
    auto mat2 = std::make_shared<MonsterCard>("Kuriboh", "Fiend", 1, 300, 200, Attribute::DARK);
    auto stardust = std::make_shared<MonsterCard>("Stardust Dragon", "Synchro", 8, 2500, 2000, Attribute::WIND, MonsterCategory::SYNCHRO);

    p1.addCardToExtraDeck(stardust);

    field.placeMonster(0, {ZoneType::MAIN_MONSTER, 0, 0}, tuner, BattlePosition::FACEUP_ATTACK, 1);
    field.placeMonster(0, {ZoneType::MAIN_MONSTER, 0, 1}, mat1, BattlePosition::FACEUP_ATTACK, 1);
    field.placeMonster(0, {ZoneType::MAIN_MONSTER, 0, 2}, mat2, BattlePosition::FACEUP_ATTACK, 1);

    ZoneLocation tunerLoc = {ZoneType::MAIN_MONSTER, 0, 0};
    std::vector<ZoneLocation> nonTunerFail = {{ZoneType::MAIN_MONSTER, 0, 1}};
    assert(!SummonEngine::canSynchroSummon(field, 0, *stardust, tunerLoc, nonTunerFail));

    std::vector<ZoneLocation> nonTunerPass = {{ZoneType::MAIN_MONSTER, 0, 1}, {ZoneType::MAIN_MONSTER, 0, 2}};
    assert(SummonEngine::canSynchroSummon(field, 0, *stardust, tunerLoc, nonTunerPass));

    // Master Rule 5: Synchro can go to MMZ 0
    auto resSynchro = SummonEngine::performSynchroSummon(p1, field, 0, stardust,
                                                         {ZoneType::MAIN_MONSTER, 0, 0},
                                                         BattlePosition::FACEUP_ATTACK,
                                                         tunerLoc, nonTunerPass, 1);
    assert(resSynchro.success);
    assert(field.getMMZSlot(0, 0)->getCard()->getName() == "Stardust Dragon");
    assert(p1.getGraveyardCount() == 3);

    // Xyz Test: Two Level 4 monsters into Number 39: Utopia (Rank 4)
    auto m4_1 = std::make_shared<MonsterCard>("Gagaga Magician", "Spellcaster", 4, 1500, 1000, Attribute::DARK);
    auto m4_2 = std::make_shared<MonsterCard>("Alexandrite Dragon", "Dragon", 4, 2000, 100, Attribute::LIGHT);
    auto utopia = std::make_shared<MonsterCard>("Number 39: Utopia", "Xyz", 4, 2500, 2000, Attribute::LIGHT, MonsterCategory::XYZ);

    p1.addCardToExtraDeck(utopia);
    field.placeMonster(0, {ZoneType::MAIN_MONSTER, 0, 3}, m4_1, BattlePosition::FACEUP_ATTACK, 1);
    field.placeMonster(0, {ZoneType::MAIN_MONSTER, 0, 4}, m4_2, BattlePosition::FACEUP_ATTACK, 1);

    std::vector<ZoneLocation> xyzMats = {{ZoneType::MAIN_MONSTER, 0, 3}, {ZoneType::MAIN_MONSTER, 0, 4}};
    assert(SummonEngine::canXyzSummon(field, 0, *utopia, xyzMats));

    auto resXyz = SummonEngine::performXyzSummon(p1, field, 0, utopia,
                                                 {ZoneType::MAIN_MONSTER, 0, 3},
                                                 BattlePosition::FACEUP_ATTACK,
                                                 xyzMats, 1);
    assert(resXyz.success);
    assert(field.getMMZSlot(0, 3)->getCard()->getName() == "Number 39: Utopia");
    // Xyz materials must be attached underneath!
    assert(field.getMMZSlot(0, 3)->getOverlayMaterials().size() == 2);

    std::cout << "  -> Synchro & Xyz Summon Tests Passed!\n";
}

void testLinkSummonAndMasterRule5() {
    std::cout << "[TEST] Running Link Summon & Master Rule 5 Zone Tests...\n";
    Player p1("Playmaker");
    Field field;

    // Link Spider: Link-1, Arrow: BOTTOM
    auto linkSpider = std::make_shared<MonsterCard>(
        "Link Spider", "Link-1", 0, 1000, -1, Attribute::EARTH,
        MonsterCategory::LINK, false, 1, LinkArrow::BOTTOM);

    // Linkuriboh: Link-1, Arrow: BOTTOM
    auto linkuriboh = std::make_shared<MonsterCard>(
        "Linkuriboh", "Link-1", 0, 300, -1, Attribute::DARK,
        MonsterCategory::LINK, false, 1, LinkArrow::BOTTOM);

    auto kuriboh = std::make_shared<MonsterCard>("Kuriboh", "Normal", 1, 300, 200, Attribute::DARK);

    p1.addCardToExtraDeck(linkSpider);
    p1.addCardToExtraDeck(linkuriboh);

    field.placeMonster(0, {ZoneType::MAIN_MONSTER, 0, 0}, kuriboh, BattlePosition::FACEUP_ATTACK, 1);

    // 1. Initially, no Link monsters are on field.
    // Can Link Monster be summoned to MMZ? Under MR5: NO! Must go to EMZ!
    auto availForLink = field.getAvailableSummonZones(0, MonsterCategory::LINK, true);
    assert(availForLink.size() == 2); // Only EMZ 0 and EMZ 1 are available!
    assert(availForLink[0].type == ZoneType::EXTRA_MONSTER);
    assert(availForLink[1].type == ZoneType::EXTRA_MONSTER);

    // 2. Summon Link Spider to EMZ 0 (Column 1)
    std::vector<ZoneLocation> linkMats = {{ZoneType::MAIN_MONSTER, 0, 0}};
    auto resLink = SummonEngine::performLinkSummon(p1, field, 0, linkSpider,
                                                   {ZoneType::EXTRA_MONSTER, 0, 0},
                                                   linkMats, 1);
    assert(resLink.success);
    assert(field.isEMZEmpty(0) == false);
    assert(field.getEMZController(0) == 0);

    // 3. Link Spider has arrow pointing BOTTOM.
    // EMZ 0 is at Column 1, so arrow BOTTOM points to Player 0's MMZ 1!
    assert(field.isMMZPointedToByLink(0, 1) == true);
    assert(field.isMMZPointedToByLink(0, 0) == false);
    assert(field.isMMZPointedToByLink(0, 2) == false);

    // 4. Now, check available zones for a second Link Monster (Linkuriboh)
    // Under MR5: EMZ 1 cannot be used because player 0 already controls EMZ 0.
    // But MMZ 1 IS POINTED TO BY LINK SPIDER!
    auto availSecondLink = field.getAvailableSummonZones(0, MonsterCategory::LINK, true);
    assert(availSecondLink.size() == 1);
    assert(availSecondLink[0].type == ZoneType::MAIN_MONSTER);
    assert(availSecondLink[0].index == 1);

    std::cout << "  -> Link Summon & Master Rule 5 Zone Tests Passed!\n";
}

int main() {
    testNormalAndTributeSummon();
    testSynchroAndXyzSummon();
    testLinkSummonAndMasterRule5();

    std::cout << "\n============================================\n";
    std::cout << "ALL MASTER RULE 5 SUMMONING TESTS PASSED!\n";
    std::cout << "============================================\n";
    return 0;
}

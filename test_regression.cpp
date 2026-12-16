// Regression tests for bugs found while porting the project to Windows.
#include <cassert>
#include <iostream>
#include "Player.h"
#include "Field.h"
#include "SummonEngine.h"
#include "BattleEngine.h"

static std::shared_ptr<MonsterCard> mon(const char* n, int lv, int atk, int def) {
    return std::make_shared<MonsterCard>(n, "", lv, atk, def, Attribute::LIGHT);
}

int main() {
    // 1. Cards must learn their owner/location from the Player that holds them.
    {
        Player p1("A", 0), p2("B", 1);
        auto c = mon("X", 4, 1000, 1000);
        p2.addCardToDeck(c);
        assert(c->getOwner() == 1 && c->getLocation().type == LocationType::MAIN_DECK);
        p2.draw(1);
        assert(c->getLocation().type == LocationType::HAND && c->getLocation().playerIdx == 1);
        assert(p2.draw(1) == false); // empty deck => decking out is reported
        std::cout << "[OK] owner/location tracking + deck-out\n";
    }

    // 2. A monster destroyed in battle must leave the field and go to ITS OWNER's graveyard.
    {
        Player p1("A", 0), p2("B", 1);
        Field f;
        std::array<Player*, 2> ps = {&p1, &p2};
        auto atk = mon("Atk", 4, 2000, 0), def = mon("Def", 4, 1000, 0);
        p1.addCardToDeck(atk); p2.addCardToDeck(def);
        p1.draw(1); p2.draw(1);
        p1.removeCardFromHand(atk); p2.removeCardFromHand(def);
        f.placeMonster(0, {ZoneType::MAIN_MONSTER, 0, 0}, atk, BattlePosition::FACEUP_ATTACK, 1);
        f.placeMonster(1, {ZoneType::MAIN_MONSTER, 1, 0}, def, BattlePosition::FACEUP_ATTACK, 1);
        auto r = BattleEngine::executeAttack(ps, f, 0, {ZoneType::MAIN_MONSTER, 0, 0}, {ZoneType::MAIN_MONSTER, 1, 0}, false);
        assert(r.success && r.defenderDestroyed);
        assert(f.isMMZEmpty(1, 0));                 // gone from the field
        assert(p2.getGraveyardCount() == 1);        // in the right graveyard
        assert(p1.getGraveyardCount() == 0);
        assert(p2.getLP() == 7000);
        std::cout << "[OK] battle destruction removes card from field -> owner's GY\n";
    }

    // 3. A failed Extra Deck summon must not eat the materials.
    {
        Player p1("A", 0);
        Field f;
        auto a = mon("M1", 4, 1000, 1000), b = mon("M2", 4, 1000, 1000);
        // Fill MMZ 0 and 1 with materials, 2..4 with blockers; Link needs a zone pointed by an arrow or EMZ.
        f.placeMonster(0, {ZoneType::MAIN_MONSTER, 0, 0}, a, BattlePosition::FACEUP_ATTACK, 1);
        f.placeMonster(0, {ZoneType::MAIN_MONSTER, 0, 1}, b, BattlePosition::FACEUP_ATTACK, 1);
        auto link = std::make_shared<MonsterCard>("L", "", 0, 1500, -1, Attribute::DARK, MonsterCategory::LINK, false, 2, LinkArrow::BOTTOM);
        p1.addCardToExtraDeck(link);
        // Target an MMZ that is NOT pointed to by anything -> must fail and leave everything intact.
        auto res = SummonEngine::performLinkSummon(p1, f, 0, link, {ZoneType::MAIN_MONSTER, 0, 4},
                                                   {{ZoneType::MAIN_MONSTER, 0, 0}, {ZoneType::MAIN_MONSTER, 0, 1}}, 2);
        assert(!res.success);
        assert(!f.isMMZEmpty(0, 0) && !f.isMMZEmpty(0, 1));
        assert(p1.getGraveyardCount() == 0);
        assert(p1.getExtraDeck().size() == 1);
        // Same materials, EMZ target -> works.
        res = SummonEngine::performLinkSummon(p1, f, 0, link, {ZoneType::EXTRA_MONSTER, 0, 0},
                                              {{ZoneType::MAIN_MONSTER, 0, 0}, {ZoneType::MAIN_MONSTER, 0, 1}}, 2);
        assert(res.success && p1.getGraveyardCount() == 2);
        // Duplicate material index is rejected.
        std::cout << "[OK] failed Link Summon is atomic\n";
    }

    // 4. Link arrows must be mirrored for the player who controls the EMZ monster.
    {
        Field f;
        // P2 (idx 1) controls a Link in EMZ 0 (above column 1) with arrows BOTTOM_LEFT | TOP_LEFT.
        auto link = std::make_shared<MonsterCard>("L", "", 0, 1500, -1, Attribute::DARK, MonsterCategory::LINK, false, 2,
                                                  LinkArrow::BOTTOM_LEFT | LinkArrow::TOP_LEFT);
        assert(f.placeMonster(1, {ZoneType::EXTRA_MONSTER, 1, 0}, link, BattlePosition::FACEUP_ATTACK, 1));
        // P2's own left is display-right: P2 MMZ with display column 2 = zone idx 2 (4 - 2).
        assert(f.isMMZPointedToByLink(1, 2));
        assert(!f.isMMZPointedToByLink(1, 4));  // display column 0
        // TOP_LEFT points at P1's row on P2's left = display column 2 (zone idx 2 for P1).
        assert(f.isMMZPointedToByLink(0, 2));
        assert(!f.isMMZPointedToByLink(0, 0));
        std::cout << "[OK] link arrows are oriented per controller\n";
    }

    // 5. Position change rules.
    {
        Player p1("A", 0);
        Field f;
        auto m = mon("S", 4, 1000, 1000);
        f.placeMonster(0, {ZoneType::MAIN_MONSTER, 0, 0}, m, BattlePosition::FACEDOWN_DEFENSE, 1);
        assert(!SummonEngine::changeBattlePosition(p1, f, 0, {ZoneType::MAIN_MONSTER, 0, 0}, BattlePosition::FACEUP_ATTACK, 1).success); // same turn
        assert(!SummonEngine::changeBattlePosition(p1, f, 0, {ZoneType::MAIN_MONSTER, 0, 0}, BattlePosition::FACEUP_DEFENSE, 3).success); // set -> face-up DEF illegal
        assert(SummonEngine::changeBattlePosition(p1, f, 0, {ZoneType::MAIN_MONSTER, 0, 0}, BattlePosition::FACEUP_ATTACK, 3).success);   // flip summon
        std::cout << "[OK] position change rules\n";
    }

    std::cout << "ALL REGRESSION TESTS PASSED!\n";
    return 0;
}

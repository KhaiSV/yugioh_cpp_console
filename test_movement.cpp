#include <iostream>
#include <cassert>
#include "MonsterCard.h"
#include "SpellCard.h"
#include "Player.h"
#include "Field.h"
#include "CardMovementManager.h"

void testBasicAndBanishMovement() {
    std::cout << "[TEST] 1. Testing Deck, Hand, GY, and Banished (Face-up & Face-down)...\n";
    Player p1("Yugi");
    Player p2("Kaiba");
    Field field;
    std::array<Player*, 2> players = {&p1, &p2};

    auto blueEyes = std::make_shared<MonsterCard>("Blue-Eyes White Dragon", "Dragon", 8, 3000, 2500, Attribute::LIGHT, MonsterCategory::NORMAL, false, 0, 0, 0, 1); // owned by p2 (1)
    p2.addCardToDeck(blueEyes);

    // Kaiba draws Blue-Eyes
    auto drawRes = CardMovementManager::drawCard(p2, 1);
    assert(drawRes.success);
    assert(p2.getHandCount() == 1);
    assert(blueEyes->getLocation().type == LocationType::HAND);

    // Place Blue-Eyes in P2's MMZ 2
    auto moveField = CardMovementManager::moveCard(players, field, blueEyes, {LocationType::MAIN_MONSTER_ZONE, 1, 2});
    assert(moveField.success);
    assert(!field.isMMZEmpty(1, 2));
    assert(blueEyes->getLocation().type == LocationType::MAIN_MONSTER_ZONE);

    // Banish Blue-Eyes Face-up
    auto banishUp = CardMovementManager::banish(players, field, blueEyes, false);
    assert(banishUp.success);
    assert(field.isMMZEmpty(1, 2));
    assert(p2.getBanishedFaceUpCount() == 1);
    assert(!blueEyes->isFaceDown());

    // Move Blue-Eyes from Banished Face-up to Banished Face-down
    auto banishDown = CardMovementManager::banish(players, field, blueEyes, true);
    assert(banishDown.success);
    assert(p2.getBanishedFaceUpCount() == 0);
    assert(p2.getBanishedFaceDownCount() == 1);
    assert(blueEyes->isFaceDown());

    // Return Blue-Eyes to Deck Bottom
    auto returnDeck = CardMovementManager::returnToDeck(players, field, blueEyes, DeckPlacement::BOTTOM);
    assert(returnDeck.success);
    assert(p2.getBanishedFaceDownCount() == 0);
    assert(p2.getDeckCount() == 1);
    assert(blueEyes->getLocation().type == LocationType::MAIN_DECK);

    std::cout << "  -> Deck, Hand, GY, and Banish movement passed!\n";
}

void testXyzMaterialMovement() {
    std::cout << "[TEST] 2. Testing Xyz Material Attachment, Detachment & Field Leave...\n";
    Player p1("Yuma");
    Player p2("Astral");
    Field field;
    std::array<Player*, 2> players = {&p1, &p2};

    auto utopia = std::make_shared<MonsterCard>("Number 39: Utopia", "Xyz", 4, 2500, 2000, Attribute::LIGHT, MonsterCategory::XYZ, false, 0, 0, 0, 0);
    auto mat1 = std::make_shared<MonsterCard>("Gagaga Magician", "Material 1", 4, 1500, 1000, Attribute::DARK, MonsterCategory::EFFECT, false, 0, 0, 0, 0);
    auto mat2 = std::make_shared<MonsterCard>("Kageki", "Material 2", 4, 200, 2000, Attribute::WIND, MonsterCategory::EFFECT, false, 0, 0, 0, 0);

    // Place Utopia in MMZ 2
    CardMovementManager::moveCard(players, field, utopia, {LocationType::MAIN_MONSTER_ZONE, 0, 2});

    // Attach materials
    CardLocation utopiaLoc = {LocationType::MAIN_MONSTER_ZONE, 0, 2};
    auto att1 = CardMovementManager::attachAsXyzMaterial(field, mat1, utopiaLoc);
    auto att2 = CardMovementManager::attachAsXyzMaterial(field, mat2, utopiaLoc);
    assert(att1.success && att2.success);
    assert(field.getMMZSlot(0, 2)->getOverlayMaterials().size() == 2);
    assert(mat1->getLocation().type == LocationType::XYZ_MATERIAL);

    // Detach mat1 to GY
    auto detachRes = CardMovementManager::detachXyzMaterial(players, field, utopiaLoc, 0, {LocationType::GRAVEYARD, 0});
    assert(detachRes.success);
    assert(field.getMMZSlot(0, 2)->getOverlayMaterials().size() == 1);
    assert(p1.getGraveyardCount() == 1);
    assert(mat1->getLocation().type == LocationType::GRAVEYARD);

    // Move Utopia to Extra Deck (leaving field).
    // Rule: Remaining attached materials (mat2) MUST be sent to GY automatically!
    auto edRes = CardMovementManager::returnToExtraDeck(players, field, utopia, false);
    assert(edRes.success);
    assert(p1.getGraveyardCount() == 2); // mat1 and mat2 now both in GY!
    assert(mat2->getLocation().type == LocationType::GRAVEYARD);
    assert(field.isMMZEmpty(0, 2));

    std::cout << "  -> Xyz Material attachment, detachment and automatic drop passed!\n";
}

void testPendulumAndFieldSpellMovement() {
    std::cout << "[TEST] 3. Testing Pendulum Zone & OCG Extra Deck Face-up Redirect Rule...\n";
    Player p1("Yuya");
    Player p2("Reiji");
    Field field;
    std::array<Player*, 2> players = {&p1, &p2};

    // Stargazer Magician (Pendulum Monster, Scale 1)
    auto stargazer = std::make_shared<MonsterCard>(
        "Stargazer Magician", "Pendulum", 5, 1200, 2400, Attribute::DARK,
        MonsterCategory::PENDULUM, false, 0, 0, 1, 0);

    // Timegazer Magician (Pendulum Monster, Scale 8)
    auto timegazer = std::make_shared<MonsterCard>(
        "Timegazer Magician", "Pendulum", 3, 1200, 600, Attribute::DARK,
        MonsterCategory::PENDULUM, false, 0, 0, 8, 0);

    // 1. Place in Left Pendulum Zone (STZ 0) and Right Pendulum Zone (STZ 4)
    auto pLeft = CardMovementManager::placeInPendulumZone(players, field, stargazer, 0, 0);
    auto pRight = CardMovementManager::placeInPendulumZone(players, field, timegazer, 0, 4);
    assert(pLeft.success);
    assert(pRight.success);
    assert(field.getSTZSlot(0, 0)->isPendulum());
    assert(field.getSTZSlot(0, 4)->isPendulum());

    // 2. Destroy Stargazer (attempt sending from FIELD to GRAVEYARD).
    // OCG RULE: Pendulum Monster sent from Field to GY redirects to FACE-UP EXTRA DECK!
    auto gyRes = CardMovementManager::sendToGraveyard(players, field, stargazer);
    assert(gyRes.success);
    assert(p1.getGraveyardCount() == 0); // NOT in GY!
    assert(p1.getExtraDeckFaceUpCount() == 1); // Redirected to Face-up Extra Deck!
    assert(stargazer->getLocation().type == LocationType::EXTRA_DECK_FACEUP);

    // 3. Testing Field Spell placement & replacement
    auto field1 = std::make_shared<SpellCard>("Mystic Mine", "Field Spell", SpellType::FIELD, 0);
    auto field2 = std::make_shared<SpellCard>("Zombie World", "Field Spell", SpellType::FIELD, 0);

    auto f1Res = CardMovementManager::activateFieldSpell(players, field, field1, 0);
    assert(f1Res.success);
    assert(field.getFieldSpell(0)->getName() == "Mystic Mine");

    // Replace with field2 -> field1 is sent to GY!
    auto f2Res = CardMovementManager::activateFieldSpell(players, field, field2, 0);
    assert(f2Res.success);
    assert(field.getFieldSpell(0)->getName() == "Zombie World");
    assert(p1.getGraveyardCount() == 1); // Mystic Mine sent to GY
    assert(field1->getLocation().type == LocationType::GRAVEYARD);

    std::cout << "  -> Pendulum redirect rule & Field spell replacement passed!\n";
}

int main() {
    testBasicAndBanishMovement();
    testXyzMaterialMovement();
    testPendulumAndFieldSpellMovement();

    std::cout << "\n============================================\n";
    std::cout << "ALL 12 CARD MOVEMENT & ZONE TESTS PASSED!\n";
    std::cout << "============================================\n";
    return 0;
}

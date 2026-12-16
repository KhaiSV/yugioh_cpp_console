#include <iostream>
#include <cassert>
#include "MonsterCard.h"
#include "SpellCard.h"
#include "TrapCard.h"
#include "Player.h"
#include "Field.h"
#include "Effect.h"
#include "ChainManager.h"
#include "CardMovementManager.h"

void testSpellSpeedAndChainResolution() {
    std::cout << "[TEST] 1. Testing Spell Speed validation and LIFO Chain Resolution...\n";
    Player p1("Yugi");
    Player p2("Kaiba");
    Field field;
    std::array<Player*, 2> players = {&p1, &p2};
    ChainManager chain;

    // Simulate dummy deck for drawing
    for (int i = 0; i < 5; ++i) p1.addCardToDeck(std::make_shared<MonsterCard>("Dummy", "Desc", 4, 1000, 1000, Attribute::EARTH));
    
    EffectContext ctx = {players, field, -1, &chain};

    int potDrawCount = 0;
    bool mstActivated = false;

    // Effect 1: Pot of Greed (Speed 1, Ignition)
    auto e1 = std::make_shared<Effect>("Draw 2 cards", EffectType::IGNITION, 1,
        [&](EffectContext& c) {
            c.players[c.activatorIdx]->draw(2);
            potDrawCount = 2;
        });

    // Effect 2: Mystical Space Typhoon (Speed 2, Quick)
    auto e2 = std::make_shared<Effect>("Destroy 1 Spell/Trap", EffectType::QUICK, 2,
        [&](EffectContext& c) {
            (void)c; // suppress unused
            mstActivated = true;
        });

    // Effect 3: Solemn Judgment (Speed 3, Counter)
    auto e3 = std::make_shared<Effect>("Negate activation", EffectType::COUNTER, 3,
        [&](EffectContext& c) {
            // Negate the previous link on the chain!
            size_t targetLink = c.chain->getStackSize() - 1; // Since current is already popped or last evaluated
            // Actually during resolution, stack is NOT popped until after. Wait, my resolveChain iterates backwards.
            // Let's just negate index 1 (the MST).
            c.chain->negateLink(1);
        });

    // 1. P1 activates Pot of Greed
    assert(chain.canAddLink(e1) == true);
    chain.addLink(e1, 0);
    assert(chain.getStackSize() == 1);
    assert(chain.getCurrentSpellSpeed() == 1);

    // 2. P2 chains Mystical Space Typhoon
    assert(chain.canAddLink(e2) == true);
    chain.addLink(e2, 1);
    assert(chain.getStackSize() == 2);
    assert(chain.getCurrentSpellSpeed() == 2);

    // 3. P1 chains Solemn Judgment
    assert(chain.canAddLink(e3) == true);
    chain.addLink(e3, 0);
    assert(chain.getStackSize() == 3);
    assert(chain.getCurrentSpellSpeed() == 3);

    // 4. Try chaining a Speed 1 or Speed 2 to Speed 3 (Should fail)
    assert(chain.canAddLink(e1) == false);
    assert(chain.canAddLink(e2) == false);

    // Resolve the chain!
    chain.resolveChain(ctx);

    // Check results:
    // Link 3 (Solemn) resolves -> negates Link 2 (MST).
    // Link 2 (MST) negated -> does not execute.
    // Link 1 (Pot of Greed) resolves -> draws 2.
    assert(mstActivated == false);
    assert(potDrawCount == 2);
    assert(p1.getHandCount() == 2);
    assert(chain.isEmpty() == true);

    std::cout << "  -> Spell Speed chain building, negation, and backward resolution passed!\n";
}

int main() {
    testSpellSpeedAndChainResolution();

    std::cout << "\n============================================\n";
    std::cout << "ALL EFFECT AND CHAIN TESTS PASSED!\n";
    std::cout << "============================================\n";
    return 0;
}

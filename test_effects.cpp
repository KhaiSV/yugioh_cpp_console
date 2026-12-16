// Tests for the card scripts, driven through ChainManager exactly like the game does (no console needed).
#include <cassert>
#include <iostream>
#include <deque>
#include "CardDatabase.h"
#include "CardMovementManager.h"
#include "CardScripts.h"
#include "ChainManager.h"
#include "EffectOps.h"
#include "Field.h"
#include "GameIO.h"
#include "MonsterCard.h"
#include "Phase.h"
#include "Player.h"
#include "SpellCard.h"

// Answers every prompt with the first option (or a queued answer) and records events/logs.
// [Design pattern] Test double (fake / stub) of the GameIO interface - see GameIO.h.
struct ScriptedIO : GameIO {
    std::vector<std::string> logs;
    std::vector<GameEvent> events;
    std::deque<int> answers;
    void log(const std::string& m) override { logs.push_back(m); }
    int choose(int, const std::string&, const std::vector<std::string>& o, bool optional) override {
        if (!answers.empty()) { int a = answers.front(); answers.pop_front(); return a; }
        return o.empty() ? (optional ? -1 : 0) : 0;
    }
    bool confirm(int, const std::string&) override { return true; }
    void queueEvent(const GameEvent& e) override { events.push_back(e); }
    void declareLoss(int, const std::string&) override {}
};

struct Duel {
    CardDatabase db;
    Player p1{"P1", 0}, p2{"P2", 1};
    Field field;
    ChainManager chain;
    ScriptedIO io;
    std::array<Player*, 2> players{&p1, &p2};
    int turn = 3;

    Duel() {
        std::string err;
        bool ok = db.load(CardDatabase::findDataFile("cards.json"), err);
        assert(ok);
        Effect::resetOncePerTurnUsage();
        chain.setLogger([](const std::string&) {});
        chain.setLinkDoneHook([this](const ChainLink& l, bool negated) {   // same clean-up the game does
            if (l.source && l.source->getType() != CardType::MONSTER && l.source->getLocation().isFieldLocation()) {
                auto sp = std::dynamic_pointer_cast<SpellCard>(l.source);
                bool ongoing = sp && (sp->getSpellType() == SpellType::CONTINUOUS || sp->getSpellType() == SpellType::EQUIP);
                if (negated || !ongoing) CardMovementManager::sendToGraveyard(players, field, l.source);
            }
        });
    }
    EffectContext ctx(int player, GameEvent* ev = nullptr) {
        return EffectContext{players, field, player, &chain, &io, turn, 0, static_cast<int>(Phase::MAIN_PHASE_1), ev, nullptr, {}, -1};
    }
    std::shared_ptr<Card> card(const char* name) {
        const CardData* d = db.findByName(name);
        assert(d && "card missing from database");
        return CardDatabase::create(*d);
    }
    std::shared_ptr<Card> inHand(Player& p, const char* name) { auto c = card(name); p.addCardToHand(c); return c; }
    std::shared_ptr<Card> inDeck(Player& p, const char* name) { auto c = card(name); p.addCardToDeck(c, DeckPlacement::TOP); return c; }
    std::shared_ptr<MonsterCard> onField(int player, int zone, const char* name, BattlePosition pos = BattlePosition::FACEUP_ATTACK) {
        auto c = std::dynamic_pointer_cast<MonsterCard>(card(name));
        c->setOwner(player);
        field.placeMonster(player, {ZoneType::MAIN_MONSTER, player, zone}, c, pos, 1);
        return c;
    }
    std::shared_ptr<Card> setTrap(int player, int zone, const char* name) {
        auto c = card(name);
        c->setOwner(player);
        field.placeSpellTrap(player, zone, c, /*isSet=*/true);
        c->setTurnPlaced(1);
        return c;
    }
    // Moves a hand Spell to the field like GameManager::activateEffect does
    void toZone(int player, const std::shared_ptr<Card>& c, int zone = 0) {
        CardMovementManager::moveCard(players, field, c, CardLocation(LocationType::SPELL_TRAP_ZONE, player, zone),
                                      DeckPlacement::SHUFFLE, BattlePosition::FACEUP_ATTACK, false, turn);
    }
    // Activate the card's first effect: condition -> cost/targets -> chain link
    bool activate(int player, const std::shared_ptr<Card>& c, GameEvent* ev = nullptr, size_t effectIdx = 0) {
        auto e = c->getEffects().at(effectIdx);
        EffectContext x = ctx(player, ev);
        x.source = c;
        if (!e->checkCondition(x)) return false;
        if (!chain.canAddLink(e)) return false;
        if (!e->activate(x)) return false;
        return chain.addLink(e, player, x.targets, c, ev);
    }
    void resolve() { chain.resolveChain(ctx(0)); }
    static bool inGY(Player& p, const std::shared_ptr<Card>& c) {
        for (auto& g : p.getGraveyard()) if (g == c) return true;
        return false;
    }
};

#define TEST(name) std::cout << "[TEST] " << name << "\n"

int main() {
    // every script must attach to a real database card
    {
        Duel d;
        for (const auto& n : CardScripts::scriptedNames()) {
            const CardData* cd = d.db.findByName(n);
            if (!cd) std::cout << "script for unknown card: " << n << "\n";
            assert(cd);
            auto c = CardDatabase::create(*cd);
            assert(c->isScripted() && (!c->getEffects().empty() || c->doesNegateTraps()));
        }
        std::cout << "[OK] " << CardScripts::scriptedNames().size() << " scripts attach to cards in the database\n";
    }

    TEST("Pot of Greed / Upstart Goblin / Graceful Charity");
    {
        Duel d;
        for (int i = 0; i < 6; ++i) d.inDeck(d.p1, "Kuriboh");
        auto pot = d.inHand(d.p1, "Pot of Greed");
        d.toZone(0, pot);
        assert(d.activate(0, pot));
        d.resolve();
        assert(d.p1.getHand().size() == 2);        // drew 2 (Pot itself left the hand when it moved to the field)
        assert(Duel::inGY(d.p1, pot));             // Normal Spell goes to the GY
        auto goblin = d.inHand(d.p1, "Upstart Goblin");
        d.toZone(0, goblin);
        assert(d.activate(0, goblin));
        d.resolve();
        assert(d.p2.getLP() == 9000);
        auto charity = d.inHand(d.p1, "Graceful Charity");
        size_t before = d.p1.getHand().size();
        d.toZone(0, charity);
        assert(d.activate(0, charity));
        d.resolve();
        assert(d.p1.getHand().size() == before - 1 + 3 - 2);   // -1: Charity moved to the field itself
    }

    TEST("Raigeki, Dark Hole, Fissure, Smashing Ground");
    {
        Duel d;
        d.onField(0, 0, "Kuriboh");
        auto big = d.onField(1, 0, "Blue-Eyes White Dragon");
        auto small = d.onField(1, 1, "Effect Veiler");
        auto fis = d.inHand(d.p1, "Fissure");
        d.toZone(0, fis);
        assert(d.activate(0, fis));
        d.resolve();
        assert(Duel::inGY(d.p2, small) && !Duel::inGY(d.p2, big));     // lowest ATK destroyed
        auto rai = d.inHand(d.p1, "Raigeki");
        d.toZone(0, rai);
        assert(d.activate(0, rai));
        d.resolve();
        assert(Duel::inGY(d.p2, big) && d.field.isMMZEmpty(1, 0));
        assert(!d.field.isMMZEmpty(0, 0));                            // own monster untouched
        auto dh = d.inHand(d.p1, "Dark Hole");
        d.toZone(0, dh);
        assert(d.activate(0, dh));
        d.resolve();
        assert(d.field.isMMZEmpty(0, 0));
        // Raigeki with nothing to destroy can't be activated
        auto rai2 = d.inHand(d.p1, "Raigeki");
        assert(!d.activate(0, rai2));
    }

    TEST("Monster Reborn + Ash Blossom negating a searcher");
    {
        Duel d;
        auto dm = d.card("Dark Magician");
        d.p2.addCardToDeck(dm);
        d.p2.draw(1);
        CardMovementManager::sendToGraveyard(d.players, d.field, dm);
        auto reborn = d.inHand(d.p1, "Monster Reborn");
        d.toZone(0, reborn);
        d.io.answers = {0};
        assert(d.activate(0, reborn));
        d.resolve();
        assert(!d.field.isMMZEmpty(0, 0));                 // summoned from the OPPONENT's graveyard to P1's field
        assert(dm->getController() == 0);

        // Foolish Burial (sends from Deck) gets negated by Ash Blossom
        Duel e;
        e.inDeck(e.p1, "Dark Magician");
        auto fb = e.inHand(e.p1, "Foolish Burial");
        e.toZone(0, fb);
        auto ash = e.inHand(e.p2, "Ash Blossom & Joyous Spring");
        assert(e.activate(0, fb));
        assert(e.activate(1, ash));                         // chains in response
        e.resolve();
        assert(e.p1.getGraveyardCount() == 1);              // only Foolish Burial itself, nothing was sent
        assert(Duel::inGY(e.p2, ash));                      // Ash was discarded as the cost
        // without a tagged effect Ash can't be activated: Pot of Greed
        Duel f;
        for (int i = 0; i < 4; ++i) f.inDeck(f.p1, "Kuriboh");
        auto pot = f.inHand(f.p1, "Pot of Greed");
        f.toZone(0, pot);
        auto ash2 = f.inHand(f.p2, "Ash Blossom & Joyous Spring");
        assert(f.activate(0, pot));
        assert(!f.activate(1, ash2));
    }

    TEST("Mirror Force, Sakuretsu Armor, Magic Cylinder react to an attack");
    {
        Duel d;
        auto a1 = d.onField(0, 0, "Blue-Eyes White Dragon");
        auto a2 = d.onField(0, 1, "Dark Magician");
        d.onField(1, 0, "Kuriboh", BattlePosition::FACEUP_DEFENSE);
        auto mf = d.setTrap(1, 0, "Mirror Force");
        GameEvent ev; ev.type = EventType::ATTACK_DECLARED; ev.playerIdx = 0; ev.card = a1;
        assert(d.activate(1, mf, &ev));
        d.resolve();
        assert(Duel::inGY(d.p1, a1) && Duel::inGY(d.p1, a2));
        // owner of the trap is not the attacker: P1 can't use P2's attack as a trigger for their own trap
        Duel e;
        auto atk = e.onField(0, 0, "Blue-Eyes White Dragon");
        auto mc = e.setTrap(1, 0, "Magic Cylinder");
        GameEvent ev2; ev2.type = EventType::ATTACK_DECLARED; ev2.playerIdx = 0; ev2.card = atk;
        assert(e.activate(1, mc, &ev2));
        e.resolve();
        assert(ev2.negated);
        assert(e.p1.getLP() == 8000 - 3000);                // Blue-Eyes' ATK inflicted to its controller
        Duel f;
        auto atk3 = f.onField(0, 0, "Dark Magician");
        auto sa = f.setTrap(0, 0, "Sakuretsu Armor");       // P1 holds the trap, P1 is the attacker: not allowed
        GameEvent ev3; ev3.type = EventType::ATTACK_DECLARED; ev3.playerIdx = 0; ev3.card = atk3;
        assert(!f.activate(0, sa, &ev3));
    }

    TEST("Solemn Judgment negates a summon and a Spell, Torrential Tribute, Trap Hole");
    {
        Duel d;
        auto sj = d.setTrap(1, 0, "Solemn Judgment");
        auto m = d.onField(0, 0, "Blue-Eyes White Dragon");
        GameEvent ev; ev.type = EventType::NORMAL_SUMMON; ev.playerIdx = 0; ev.card = m;
        assert(d.activate(1, sj, &ev));
        assert(d.p2.getLP() == 4000);                       // paid half
        d.resolve();
        assert(ev.negated && Duel::inGY(d.p1, m));

        Duel e;
        for (int i = 0; i < 4; ++i) e.inDeck(e.p1, "Kuriboh");
        auto pot = e.inHand(e.p1, "Pot of Greed");
        e.toZone(0, pot);
        auto sj2 = e.setTrap(1, 0, "Solemn Judgment");
        assert(e.activate(0, pot));
        assert(e.activate(1, sj2));
        e.resolve();
        assert(e.p1.getHand().empty());                     // Pot was negated: no cards drawn
        assert(Duel::inGY(e.p1, pot));

        Duel f;
        auto big = f.onField(0, 0, "Blue-Eyes White Dragon");
        auto small = f.onField(0, 1, "Kuriboh");
        auto th = f.setTrap(1, 0, "Trap Hole");
        GameEvent e1; e1.type = EventType::NORMAL_SUMMON; e1.playerIdx = 0; e1.card = small;   // ATK 300 < 1000
        assert(!f.activate(1, th, &e1));
        GameEvent e2; e2.type = EventType::NORMAL_SUMMON; e2.playerIdx = 0; e2.card = big;
        assert(f.activate(1, th, &e2));
        f.resolve();
        assert(Duel::inGY(f.p1, big) && !Duel::inGY(f.p1, small));
    }

    TEST("Effect Veiler (hand trap), Kuriboh, D.D. Crow");
    {
        Duel d;                                             // turn player is P1 (index 0)
        auto target = d.onField(0, 0, "Dark Magician");
        auto ownVeiler = d.inHand(d.p1, "Effect Veiler");
        assert(!d.activate(0, ownVeiler));                  // not on the opponent's turn
        auto veiler = d.inHand(d.p2, "Effect Veiler");
        assert(d.activate(1, veiler));                      // P2 negates P1's monster during P1's Main Phase
        assert(Duel::inGY(d.p2, veiler));                   // discarded as the cost
        d.resolve();
        assert(target->isEffectNegated());

        Duel e;
        auto atk = e.onField(0, 0, "Blue-Eyes White Dragon");
        auto kuri = e.inHand(e.p2, "Kuriboh");
        GameEvent ev; ev.type = EventType::ATTACK_DECLARED; ev.playerIdx = 0; ev.card = atk;
        assert(e.activate(1, kuri, &ev));
        e.resolve();
        assert(ev.protectedPlayer == 1);
        auto ownKuri = e.inHand(e.p1, "Kuriboh");
        assert(!e.activate(0, ownKuri, &ev));               // reacts only to the OPPONENT's attack

        Duel f;
        auto crow = f.inHand(f.p1, "D.D. Crow");
        assert(!f.activate(0, crow));                       // opponent's Graveyard is empty
        auto fodder = f.card("Kuriboh");
        f.p2.addCardToDeck(fodder);
        f.p2.draw(1);
        CardMovementManager::sendToGraveyard(f.players, f.field, fodder);
        assert(f.activate(0, crow));
        f.resolve();
        assert(fodder->getLocation().type == LocationType::BANISHED_FACEUP);
    }

    TEST("Triggers: Sangan search condition, Man-Eater Bug target");
    {
        Duel d;
        d.inDeck(d.p1, "Kuriboh");                          // ATK 300: a legal Sangan target
        auto sangan = d.card("Sangan");
        d.p1.addCardToDeck(sangan);
        d.p1.draw(1);
        // Sangan is in the hand: no trigger yet; then send it to the GY from the field
        auto s = d.onField(0, 0, "Sangan");
        GameEvent ev; ev.type = EventType::SENT_TO_GY; ev.playerIdx = 0; ev.card = s; ev.from = s->getLocation();
        CardMovementManager::sendToGraveyard(d.players, d.field, s);
        // the trigger effect is zone-restricted to the graveyard, and the game enumerates it from there
        EffectContext x = d.ctx(0, &ev);
        x.source = s;
        auto eff = s->getEffects().at(0);
        assert(eff->getTriggerEvent() == EventType::SENT_TO_GY && (eff->getZones() & Z_GRAVE));
        assert(eff->checkCondition(x));
        eff->activate(x);
        d.chain.addLink(eff, 0, x.targets, s, &ev, true);
        d.resolve();
        bool kuribohInHand = false;
        for (auto& c : d.p1.getHand()) if (c->getName() == "Kuriboh") kuribohInHand = true;
        assert(kuribohInHand);

        Duel e;
        auto bug = e.onField(0, 0, "Man-Eater Bug");
        auto victim = e.onField(1, 0, "Blue-Eyes White Dragon");
        GameEvent fl; fl.type = EventType::FLIPPED; fl.playerIdx = 0; fl.card = bug;
        e.io.answers = {0};                                 // first option = opponent's monsters
        auto eff2 = bug->getEffects().at(0);
        EffectContext y = e.ctx(0, &fl);
        y.source = bug;
        assert(eff2->checkCondition(y));
        assert(eff2->activate(y));
        e.chain.addLink(eff2, 0, y.targets, bug, &fl, true);
        e.resolve();
        assert(Duel::inGY(e.p2, victim));
    }

    TEST("Equip Spell bonus lasts only while the Spell is on the field; MST destroys it");
    {
        Duel d;
        auto mon = d.onField(0, 0, "Kuriboh");
        auto axe = d.inHand(d.p1, "Axe of Despair");
        d.toZone(0, axe, 0);
        assert(d.activate(0, axe));
        d.resolve();
        assert(mon->getAtk() == 1300);
        assert(axe->getLocation().type == LocationType::SPELL_TRAP_ZONE);   // equip stays
        auto mst = d.inHand(d.p2, "Mystical Space Typhoon");
        d.toZone(1, mst, 0);
        assert(d.activate(1, mst));
        d.resolve();
        assert(Duel::inGY(d.p1, axe));
        assert(mon->getAtk() == 300);
    }

    TEST("Costs: Cosmic Cyclone pays LP only after a target is chosen");
    {
        Duel d;
        auto trap = d.setTrap(1, 0, "Mirror Force");
        auto cc = d.inHand(d.p1, "Cosmic Cyclone");
        d.toZone(0, cc);
        assert(d.activate(0, cc));
        assert(d.p1.getLP() == 7000);
        d.resolve();
        assert(trap->getLocation().type == LocationType::BANISHED_FACEUP);
        // cancel: no target chosen => nothing is paid
        Duel e;
        auto cc2 = e.inHand(e.p1, "Cosmic Cyclone");
        e.toZone(0, cc2);
        assert(!e.activate(0, cc2));                         // no Spell/Trap on the field to target
        assert(e.p1.getLP() == 8000);
    }

    std::cout << "ALL EFFECT SCRIPT TESTS PASSED!\n";
    return 0;
}

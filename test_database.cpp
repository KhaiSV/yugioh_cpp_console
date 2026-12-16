#include <cassert>
#include <iostream>
#include <set>
#include "CardDatabase.h"
#include "Json.h"
#include "MonsterCard.h"
#include "SpellCard.h"
#include "TrapCard.h"

int main() {
    // --- JSON parser
    {
        Json j = Json::parse(R"({"a":[1,2.5,-3],"s":"xé😀\n","t":true,"n":null,"o":{"k":"v"}})");
        assert(j["a"].size() == 3 && j["a"][1].asDouble() == 2.5 && j["a"][2].asInt() == -3);
        assert(j["s"].asString() == "x\xC3\xA9\xF0\x9F\x98\x80\n");   // e-acute + emoji decoded to UTF-8
        assert(j["t"].asBool() && j["n"].isNull() && j["o"]["k"].asString() == "v");
        assert(j["missing"]["deeper"].isNull());
        bool threw = false;
        try { Json::parse("{\"a\":}"); } catch (const std::runtime_error&) { threw = true; }
        assert(threw);
        threw = false;
        try { Json::parse("[1,2] x"); } catch (const std::runtime_error&) { threw = true; }
        assert(threw);
        std::cout << "[OK] JSON parser\n";
    }

    // --- card database: load everything and build every card
    CardDatabase db;
    std::string err;
    bool ok = db.load(CardDatabase::findDataFile("cards.json"), err);
    if (!ok) std::cout << err << "\n";
    assert(ok);
    assert(db.size() == 10000);

    int monsters = 0, spells = 0, traps = 0, tuners = 0;
    std::set<MonsterCategory> cats;
    std::set<int> ids;
    for (const CardData& d : db.all()) {
        assert(ids.insert(d.id).second);            // ids are unique
        auto c = CardDatabase::create(d);
        assert(c && c->getCardId() == d.id && c->getName() == d.name && !c->getDescription().empty());
        if (auto m = std::dynamic_pointer_cast<MonsterCard>(c)) {
            ++monsters; cats.insert(m->getCategory());
            if (m->isTuner()) ++tuners;
            if (m->getCategory() == MonsterCategory::LINK) {
                assert(m->getLinkRating() >= 1 && m->getLinkArrows() != 0 && m->getDef() == -1 && m->getLevel() == 0);
            }
            if (m->getCategory() == MonsterCategory::XYZ) assert(m->getRank() >= 0);   // a few "Number F0" Xyz really are Rank 0
            if (m->getCategory() == MonsterCategory::NORMAL || m->getCategory() == MonsterCategory::EFFECT) {
                assert(m->getLevel() >= 1);
            }
        } else if (std::dynamic_pointer_cast<SpellCard>(c)) ++spells;
        else if (std::dynamic_pointer_cast<TrapCard>(c)) ++traps;
        else assert(false);
    }
    assert(monsters + spells + traps == 10000);
    assert(spells > 100 && traps > 50 && tuners > 20);
    for (auto cat : {MonsterCategory::NORMAL, MonsterCategory::EFFECT, MonsterCategory::FUSION, MonsterCategory::SYNCHRO,
                     MonsterCategory::XYZ, MonsterCategory::LINK, MonsterCategory::RITUAL, MonsterCategory::PENDULUM}) {
        assert(cats.count(cat));
    }

    const CardData* veiler = db.findByName("effect veiler");   // case-insensitive lookup
    assert(veiler);
    auto v = std::dynamic_pointer_cast<MonsterCard>(db.create(veiler->id));
    assert(v && v->isTuner() && v->getLevel() == 1 && v->getCategory() == MonsterCategory::EFFECT);
    assert(db.create(veiler->id).get() != db.create(veiler->id).get());   // every copy is its own object
    assert(db.find(-5) == nullptr && db.create(-5) == nullptr);
    std::cout << "[OK] card database: " << monsters << " monsters, " << spells << " spells, " << traps << " traps\n";

    // --- default decks
    for (const char* f : {"decks/player1.json", "decks/player2.json"}) {
        DeckList d;
        bool dok = db.loadDeck(CardDatabase::findDataFile(f), d, err);
        if (!dok) std::cout << err << "\n";
        assert(dok);
        assert(d.main.size() == 40 && d.extra.size() == 15);
        int scripted = 0;
        for (const auto& c : d.main) {
            auto m = std::dynamic_pointer_cast<MonsterCard>(c);
            if (m) assert(m->canBeNormalSummoned());
            if (c->isScripted()) ++scripted;
        }
        assert(scripted >= 30);   // decks are built around cards with implemented effects
        for (const auto& c : d.extra) {
            auto m = std::dynamic_pointer_cast<MonsterCard>(c);
            assert(m && m->isExtraDeckMonster());
        }
    }
    std::cout << "[OK] default decks load and are valid\n";

    // --- deck error reporting
    DeckList d;
    assert(!db.loadDeck("no/such/file.json", d, err) && !err.empty());
    std::cout << "ALL DATABASE TESTS PASSED!\n";
    return 0;
}

// Card scripts: the game rules each implemented card follows. Descriptions are short summaries written for
// this project; they are not the official card texts (those live in data/cards.json).
#include "CardScripts.h"
#include "ChainManager.h"
#include "EffectOps.h"
#include "Field.h"
#include "GameIO.h"
#include "Phase.h"
#include "Player.h"
#include "SpellCard.h"
#include "TrapCard.h"
#include <algorithm>
#include <functional>
#include <map>

using Ops::CardPtr;

namespace {

using Script = std::function<void(const CardPtr&)>;

std::map<std::string, Script>& registry() {
// [Design pattern] Registry + Singleton (function-local static): the one name -> script table behind CardScripts::attach().
    static std::map<std::string, Script> r;
    return r;
}

std::shared_ptr<Effect> add(const CardPtr& c, const std::string& desc, EffectType type, int speed,
                            EffectFunc resolve, ConditionFunc cond = nullptr) {
    auto e = std::make_shared<Effect>(desc, type, speed, std::move(resolve), std::move(cond));
    e->setSourceCard(c);
    c->addEffect(e);
    return e;
}

// ---------------------------------------------------------------- small helpers
int me(const EffectContext& c) { return c.activatorIdx; }
int opp(const EffectContext& c) { return 1 - c.activatorIdx; }

MonsterSlot* slotOf(EffectContext& ctx, const CardPtr& card) {
    CardLocation l = card->getLocation();
    if (l.type == LocationType::MAIN_MONSTER_ZONE) return ctx.field.getMMZSlot(l.playerIdx, l.zoneIdx);
    if (l.type == LocationType::EXTRA_MONSTER_ZONE) return ctx.field.getEMZSlot(l.zoneIdx);
    return nullptr;
}

bool isAttackPosition(EffectContext& ctx, const CardPtr& card) {
    MonsterSlot* s = slotOf(ctx, card);
    return s && s->getPosition() == BattlePosition::FACEUP_ATTACK;
}

bool isSpellOrTrap(const CardPtr& c) { return c && c->getType() != CardType::MONSTER; }

bool isFieldSpell(const CardPtr& c) {
    auto s = std::dynamic_pointer_cast<SpellCard>(c);
    return s && s->getSpellType() == SpellType::FIELD;
}

std::vector<CardPtr> monstersIn(const std::vector<CardPtr>& v) {
    return Ops::filter(v, [](const CardPtr& c) { return Ops::isMonster(c); });
}

std::vector<CardPtr> otherSpellTraps(const EffectContext& c, int player) {
    return Ops::filter(Ops::spellTrapsOnField(c, player), [&](const CardPtr& x) { return x != c.source; });
}

std::vector<CardPtr> bothSides(std::vector<CardPtr> a, const std::vector<CardPtr>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

std::vector<CardPtr> faceUpMonsters(const EffectContext& c, int player) {
    return Ops::monstersOnField(c, player, true);
}

// Responding to the previous chain link (while choosing whether to activate)
const ChainLink* lastLink(const EffectContext& c) { return (c.chain && !c.chain->isEmpty()) ? c.chain->topLink() : nullptr; }
const ChainLink* oppLink(const EffectContext& c) {
    const ChainLink* l = lastLink(c);
    return (l && l->activatorIdx != c.activatorIdx) ? l : nullptr;
}
// During resolution: the link this effect responded to
const ChainLink* respondedLink(const EffectContext& c) {
    return (c.chain && c.linkIndex > 0) ? &c.chain->getLink(static_cast<size_t>(c.linkIndex - 1)) : nullptr;
}
void negateRespondedLink(EffectContext& c) {
    if (c.chain && c.linkIndex > 0) c.chain->negateLink(static_cast<size_t>(c.linkIndex - 1));
}

bool oppAttacks(const EffectContext& c) {
    return c.event && c.event->type == EventType::ATTACK_DECLARED && c.event->playerIdx != c.activatorIdx;
}
bool oppSummons(const EffectContext& c) {
    return c.event && isSummonEvent(c.event->type) && c.event->playerIdx != c.activatorIdx && Ops::onField(c.event->card);
}
bool isMainPhase(const EffectContext& c) {
    return c.phase == static_cast<int>(Phase::MAIN_PHASE_1) || c.phase == static_cast<int>(Phase::MAIN_PHASE_2);
}

int atkOf(const CardPtr& c) { auto m = Ops::asMonster(c); return m ? m->getAtk() : 0; }
int defOf(const CardPtr& c) { auto m = Ops::asMonster(c); return m ? m->getDef() : 0; }
int levelOf(const CardPtr& c) { auto m = Ops::asMonster(c); return m ? m->getLevel() : 0; }
bool raceIs(const CardPtr& c, const char* r) { return Ops::isMonster(c) && c->getRace() == r; }

// Asks for one card from `options` and stores it as the effect's target.
ActivateFunc chooseTarget(const std::string& prompt, std::function<std::vector<CardPtr>(EffectContext&)> options) {
    return [prompt, options](EffectContext& x) {
        CardPtr t = Ops::pick(x, me(x), prompt, options(x), true);
        if (!t) return false;
        x.targets = {t};
        return true;
    };
}

// -------- spell / trap builders
std::shared_ptr<Effect> normalSpell(const CardPtr& c, const std::string& desc, EffectFunc resolve, ConditionFunc cond = nullptr) {
    auto e = add(c, desc, EffectType::IGNITION, 1, std::move(resolve), std::move(cond));
    e->withZones(Z_HAND | Z_SPELLTRAP);
    return e;
}
std::shared_ptr<Effect> quickSpell(const CardPtr& c, const std::string& desc, EffectFunc resolve, ConditionFunc cond = nullptr) {
    auto e = add(c, desc, EffectType::QUICK, 2, std::move(resolve), std::move(cond));
    e->withZones(Z_HAND | Z_SPELLTRAP);
    return e;
}
std::shared_ptr<Effect> trap(const CardPtr& c, const std::string& desc, EffectFunc resolve, ConditionFunc cond = nullptr, int speed = 2) {
    auto e = add(c, desc, speed == 3 ? EffectType::COUNTER : EffectType::QUICK, speed, std::move(resolve), std::move(cond));
    e->withZones(Z_SPELLTRAP);
    return e;
}
std::shared_ptr<Effect> handQuick(const CardPtr& c, const std::string& desc, EffectFunc resolve, ConditionFunc cond) {
    auto e = add(c, desc, EffectType::QUICK, 2, std::move(resolve), std::move(cond));
    e->withZones(Z_HAND);
    return e;
}

// ================================================================= SPELLS
void potOfGreed(const CardPtr& c) {
    normalSpell(c, "Draw 2 cards.", [](EffectContext& x) { Ops::draw(x, me(x), 2); },
                [](const EffectContext& x) { return Ops::deck(x, me(x)).size() >= 2; })->withTags(TAG_DRAW);
}

void upstartGoblin(const CardPtr& c) {
    normalSpell(c, "Draw 1 card; your opponent gains 1000 LP.", [](EffectContext& x) {
        Ops::draw(x, me(x), 1);
        Ops::gainLP(x, opp(x), 1000);
    }, [](const EffectContext& x) { return !Ops::deck(x, me(x)).empty(); })->withTags(TAG_DRAW);
}

void potOfDesires(const CardPtr& c) {
    auto e = normalSpell(c, "Banish the top 10 cards of your Deck face-down; draw 2 cards.",
        [](EffectContext& x) { Ops::draw(x, me(x), 2); },
        [](const EffectContext& x) { return Ops::deck(x, me(x)).size() >= 10; });
    e->withTags(TAG_DRAW);
    e->withActivation([](EffectContext& x) {
        auto d = Ops::deck(x, me(x));
        for (size_t i = 0; i < 10; ++i) Ops::banish(x, d[d.size() - 1 - i], true);
        return true;
    });
}

void allureOfDarkness(const CardPtr& c) {
    normalSpell(c, "Draw 2 cards, then banish 1 DARK monster from your hand (or reveal your hand).", [](EffectContext& x) {
        Ops::draw(x, me(x), 2);
        auto dark = Ops::filter(Ops::hand(x, me(x)), [](const CardPtr& k) {
            auto m = Ops::asMonster(k); return m && m->getAttribute() == Attribute::DARK; });
        if (dark.empty()) { Ops::log(x, x.players[me(x)]->getName() + " has no DARK monster and reveals their hand."); return; }
        Ops::banish(x, Ops::pick(x, me(x), "Choose a DARK monster in your hand to banish", dark), true);
    }, [](const EffectContext& x) { return Ops::deck(x, me(x)).size() >= 2; })->withTags(TAG_DRAW);
}

void raigeki(const CardPtr& c) {
    normalSpell(c, "Destroy all monsters your opponent controls.", [](EffectContext& x) {
        for (auto& m : Ops::monstersOnField(x, opp(x))) Ops::destroy(x, m);
    }, [](const EffectContext& x) { return !Ops::monstersOnField(x, opp(x)).empty(); })->withTags(TAG_DESTROY);
}

void darkHole(const CardPtr& c) {
    normalSpell(c, "Destroy all monsters on the field.", [](EffectContext& x) {
        for (int p : {opp(x), me(x)}) for (auto& m : Ops::monstersOnField(x, p)) Ops::destroy(x, m);
    }, [](const EffectContext& x) { return !Ops::monstersOnField(x, 0).empty() || !Ops::monstersOnField(x, 1).empty(); })
        ->withTags(TAG_DESTROY);
}

void harpiesFeatherDuster(const CardPtr& c) {
    normalSpell(c, "Destroy all Spells/Traps your opponent controls.", [](EffectContext& x) {
        for (auto& k : Ops::spellTrapsOnField(x, opp(x))) Ops::destroy(x, k);
    }, [](const EffectContext& x) { return !Ops::spellTrapsOnField(x, opp(x)).empty(); })->withTags(TAG_DESTROY);
}

void heavyStorm(const CardPtr& c) {
    normalSpell(c, "Destroy all other Spells/Traps on the field.", [](EffectContext& x) {
        for (int p : {opp(x), me(x)}) for (auto& k : otherSpellTraps(x, p)) Ops::destroy(x, k);
    }, [](const EffectContext& x) { return !otherSpellTraps(x, 0).empty() || !otherSpellTraps(x, 1).empty(); })
        ->withTags(TAG_DESTROY);
}

void giantTrunade(const CardPtr& c) {
    normalSpell(c, "Return all other Spells/Traps on the field to the hand.", [](EffectContext& x) {
        for (int p : {opp(x), me(x)}) for (auto& k : otherSpellTraps(x, p)) Ops::returnToHand(x, k);
    }, [](const EffectContext& x) { return !otherSpellTraps(x, 0).empty() || !otherSpellTraps(x, 1).empty(); });
}

void lightningVortex(const CardPtr& c) {
    auto e = normalSpell(c, "Discard 1 card; destroy all face-up monsters your opponent controls.", [](EffectContext& x) {
        for (auto& m : faceUpMonsters(x, opp(x))) Ops::destroy(x, m);
    }, [](const EffectContext& x) { return !Ops::hand(x, me(x)).empty() && !faceUpMonsters(x, opp(x)).empty(); });
    e->withTags(TAG_DESTROY);
    e->withActivation([](EffectContext& x) {
        CardPtr d = Ops::pick(x, me(x), "Choose a card to discard", Ops::hand(x, me(x)), true);
        if (!d) return false;
        Ops::discard(x, me(x), d);
        return true;
    });
}

void fissure(const CardPtr& c) {
    normalSpell(c, "Destroy the face-up opponent's monster with the lowest ATK.", [](EffectContext& x) {
        auto ms = faceUpMonsters(x, opp(x));
        if (ms.empty()) return;
        int lowest = atkOf(*std::min_element(ms.begin(), ms.end(), [](const CardPtr& a, const CardPtr& b) { return atkOf(a) < atkOf(b); }));
        auto tied = Ops::filter(ms, [&](const CardPtr& m) { return atkOf(m) == lowest; });
        Ops::destroy(x, Ops::pick(x, me(x), "Choose the monster to destroy (lowest ATK)", tied));
    }, [](const EffectContext& x) { return !faceUpMonsters(x, opp(x)).empty(); })->withTags(TAG_DESTROY);
}

void smashingGround(const CardPtr& c) {
    normalSpell(c, "Destroy the opponent's monster with the highest DEF.", [](EffectContext& x) {
        auto ms = faceUpMonsters(x, opp(x));
        if (ms.empty()) return;
        int highest = defOf(*std::max_element(ms.begin(), ms.end(), [](const CardPtr& a, const CardPtr& b) { return defOf(a) < defOf(b); }));
        auto tied = Ops::filter(ms, [&](const CardPtr& m) { return defOf(m) == highest; });
        Ops::destroy(x, Ops::pick(x, me(x), "Choose the monster to destroy (highest DEF)", tied));
    }, [](const EffectContext& x) { return !faceUpMonsters(x, opp(x)).empty(); })->withTags(TAG_DESTROY);
}

void hammerShot(const CardPtr& c) {
    normalSpell(c, "Destroy the Attack Position monster with the highest ATK on the field.", [](EffectContext& x) {
        std::vector<CardPtr> atk;
        for (int p : {0, 1}) for (auto& m : Ops::monstersOnField(x, p, true)) if (isAttackPosition(x, m)) atk.push_back(m);
        if (atk.empty()) return;
        int highest = atkOf(*std::max_element(atk.begin(), atk.end(), [](const CardPtr& a, const CardPtr& b) { return atkOf(a) < atkOf(b); }));
        auto tied = Ops::filter(atk, [&](const CardPtr& m) { return atkOf(m) == highest; });
        Ops::destroy(x, Ops::pick(x, me(x), "Choose the monster to destroy (highest ATK)", tied));
    }, [](const EffectContext& x) {
        EffectContext& y = const_cast<EffectContext&>(x);
        for (int p : {0, 1}) for (auto& m : Ops::monstersOnField(x, p, true)) if (isAttackPosition(y, m)) return true;
        return false;
    })->withTags(TAG_DESTROY);
}

void cardDestruction(const CardPtr& c) {
    normalSpell(c, "Both players discard their hands, then draw that many cards.", [](EffectContext& x) {
        int n[2] = {0, 0};
        for (int p : {me(x), opp(x)}) {
            auto h = Ops::hand(x, p);
            n[p] = static_cast<int>(h.size());
            for (auto& k : h) Ops::discard(x, p, k);
        }
        for (int p : {me(x), opp(x)}) Ops::draw(x, p, n[p]);
    }, [](const EffectContext& x) { return !Ops::hand(x, me(x)).empty() && !Ops::deck(x, me(x)).empty(); })->withTags(TAG_DRAW);
}

void gracefulCharity(const CardPtr& c) {
    normalSpell(c, "Draw 3 cards, then discard 2 cards.", [](EffectContext& x) {
        Ops::draw(x, me(x), 3);
        for (int i = 0; i < 2; ++i) {
            auto h = Ops::hand(x, me(x));
            if (h.empty()) break;
            Ops::discard(x, me(x), Ops::pick(x, me(x), "Discard a card (" + std::to_string(i + 1) + "/2)", h));
        }
    }, [](const EffectContext& x) { return Ops::deck(x, me(x)).size() >= 3; })->withTags(TAG_DRAW);
}

void potOfAvarice(const CardPtr& c) {
    auto e = normalSpell(c, "Return 5 of your monsters in the GY to the Deck, then draw 2 cards.", [](EffectContext& x) {
        for (auto& t : x.targets) if (t->getLocation().type == LocationType::GRAVEYARD) Ops::returnToDeck(x, t);
        Ops::draw(x, me(x), 2);
    }, [](const EffectContext& x) { return monstersIn(Ops::graveyard(x, me(x))).size() >= 5; });
    e->withTags(TAG_DRAW | TAG_GRAVE);
    e->withActivation([](EffectContext& x) {
        auto chosen = Ops::pickUpTo(x, me(x), "Choose a monster in your GY to return to the Deck", monstersIn(Ops::graveyard(x, me(x))), 5);
        if (chosen.size() < 5) return false;
        x.targets = chosen;
        return true;
    });
}

void monsterReborn(const CardPtr& c) {
    auto candidates = [](const EffectContext& x) {
        return bothSides(monstersIn(Ops::graveyard(x, 0)), monstersIn(Ops::graveyard(x, 1)));
    };
    auto e = normalSpell(c, "Special Summon 1 monster from either Graveyard.", [](EffectContext& x) {
        if (x.targets.empty()) return;
        CardPtr t = x.targets[0];
        if (t->getLocation().type != LocationType::GRAVEYARD) { Ops::log(x, "The target is no longer in the Graveyard."); return; }
        Ops::specialSummon(x, me(x), t);
    }, [candidates](const EffectContext& x) { return Ops::freeMonsterZones(x, me(x)) > 0 && !candidates(x).empty(); });
    e->withTags(TAG_SPECIAL_SUMMON | TAG_GRAVE);
    e->withActivation([candidates](EffectContext& x) {
        CardPtr t = Ops::pick(x, me(x), "Choose a monster in a Graveyard to Special Summon", candidates(x), true);
        if (!t) return false;
        x.targets = {t};
        return true;
    });
}

void foolishBurial(const CardPtr& c) {
    normalSpell(c, "Send 1 monster from your Deck to the Graveyard.", [](EffectContext& x) {
        auto ms = monstersIn(Ops::deck(x, me(x)));
        Ops::sendToGY(x, Ops::pick(x, me(x), "Choose a monster to send from your Deck to the GY", ms));
        x.players[me(x)]->shuffleDeck();
    }, [](const EffectContext& x) { return !monstersIn(Ops::deck(x, me(x))).empty(); })->withTags(TAG_DECK_TO_GY);
}

void terraforming(const CardPtr& c) {
    normalSpell(c, "Add 1 Field Spell from your Deck to your hand.", [](EffectContext& x) {
        auto fs = Ops::filter(Ops::deck(x, me(x)), isFieldSpell);
        Ops::addToHand(x, me(x), Ops::pick(x, me(x), "Choose a Field Spell to add to your hand", fs));
    }, [](const EffectContext& x) { return !Ops::filter(Ops::deck(x, me(x)), isFieldSpell).empty(); })->withTags(TAG_SEARCH);
}

void reinforcementOfTheArmy(const CardPtr& c) {
    auto warriors = [](const CardPtr& k) { return raceIs(k, "Warrior") && levelOf(k) <= 4 && levelOf(k) > 0; };
    normalSpell(c, "Add 1 Level 4 or lower Warrior from your Deck to your hand.", [warriors](EffectContext& x) {
        auto ws = Ops::filter(Ops::deck(x, me(x)), warriors);
        Ops::addToHand(x, me(x), Ops::pick(x, me(x), "Choose a Warrior to add to your hand", ws));
    }, [warriors](const EffectContext& x) { return !Ops::filter(Ops::deck(x, me(x)), warriors).empty(); })->withTags(TAG_SEARCH);
}

void tradeIn(const CardPtr& c) {
    auto lv8 = [](const CardPtr& k) { return Ops::isMonster(k) && levelOf(k) == 8; };
    auto e = normalSpell(c, "Discard a Level 8 monster; draw 2 cards.", [](EffectContext& x) { Ops::draw(x, me(x), 2); },
        [lv8](const EffectContext& x) { return !Ops::filter(Ops::hand(x, me(x)), lv8).empty() && Ops::deck(x, me(x)).size() >= 2; });
    e->withTags(TAG_DRAW);
    e->withActivation([lv8](EffectContext& x) {
        CardPtr d = Ops::pick(x, me(x), "Choose a Level 8 monster to discard", Ops::filter(Ops::hand(x, me(x)), lv8), true);
        if (!d) return false;
        Ops::discard(x, me(x), d);
        return true;
    });
}

void oneForOne(const CardPtr& c) {
    auto lv1 = [](const CardPtr& k) { return Ops::isMonster(k) && levelOf(k) == 1; };
    auto e = normalSpell(c, "Send 1 monster from your hand to the GY; Special Summon a Level 1 monster from your hand or Deck.",
        [lv1](EffectContext& x) {
            auto pool = bothSides(Ops::filter(Ops::hand(x, me(x)), lv1), Ops::filter(Ops::deck(x, me(x)), lv1));
            CardPtr t = Ops::pick(x, me(x), "Choose a Level 1 monster to Special Summon", pool);
            if (!t) return;
            bool wasInDeck = t->getLocation().type == LocationType::MAIN_DECK;
            Ops::specialSummon(x, me(x), t);
            if (wasInDeck) x.players[me(x)]->shuffleDeck();
        },
        [lv1](const EffectContext& x) {
            if (Ops::freeMonsterZones(x, me(x)) == 0) return false;
            auto handMs = monstersIn(Ops::hand(x, me(x)));
            if (handMs.empty()) return false;
            size_t inDeck = Ops::filter(Ops::deck(x, me(x)), lv1).size();
            size_t inHand = Ops::filter(handMs, lv1).size();
            return inDeck > 0 || (inHand > 0 && handMs.size() > 1);   // the cost must not be the only Level 1
        });
    e->withTags(TAG_SPECIAL_SUMMON | TAG_SS_FROM_DECK);
    e->withActivation([](EffectContext& x) {
        CardPtr d = Ops::pick(x, me(x), "Choose a monster in your hand to send to the GY", monstersIn(Ops::hand(x, me(x))), true);
        if (!d) return false;
        Ops::sendToGY(x, d);
        return true;
    });
}

void emergencyTeleport(const CardPtr& c) {
    auto psychic = [](const CardPtr& k) { return raceIs(k, "Psychic") && levelOf(k) <= 3 && levelOf(k) > 0; };
    auto pool = [psychic](const EffectContext& x) {
        return bothSides(Ops::filter(Ops::hand(x, me(x)), psychic), Ops::filter(Ops::deck(x, me(x)), psychic));
    };
    normalSpell(c, "Special Summon 1 Level 3 or lower Psychic monster from your hand or Deck.", [pool](EffectContext& x) {
        CardPtr t = Ops::pick(x, me(x), "Choose a Psychic monster to Special Summon", pool(x));
        if (!t) return;
        bool wasInDeck = t->getLocation().type == LocationType::MAIN_DECK;
        Ops::specialSummon(x, me(x), t);
        if (wasInDeck) x.players[me(x)]->shuffleDeck();
    }, [pool](const EffectContext& x) { return Ops::freeMonsterZones(x, me(x)) > 0 && !pool(x).empty(); })
        ->withTags(TAG_SPECIAL_SUMMON | TAG_SS_FROM_DECK);
}

void bookOfMoon(const CardPtr& c) {
    auto e = quickSpell(c, "Turn 1 face-up monster on the field face-down in Defense Position.", [](EffectContext& x) {
        if (x.targets.empty() || !Ops::onField(x.targets[0])) return;
        MonsterSlot* s = slotOf(x, x.targets[0]);
        if (s && s->getPosition() != BattlePosition::FACEDOWN_DEFENSE && s->changePosition(BattlePosition::FACEDOWN_DEFENSE)) {
            Ops::log(x, x.targets[0]->getName() + " was turned face-down.");
        } else {
            Ops::log(x, "It could not be turned face-down.");
        }
    }, [](const EffectContext& x) { return !faceUpMonsters(x, 0).empty() || !faceUpMonsters(x, 1).empty(); });
    e->withActivation(chooseTarget("Choose a face-up monster to turn face-down", [](EffectContext& x) {
        return bothSides(faceUpMonsters(x, 0), faceUpMonsters(x, 1));
    }));
}

void mysticalSpaceTyphoon(const CardPtr& c) {
    auto e = quickSpell(c, "Destroy 1 Spell/Trap on the field.", [](EffectContext& x) {
        if (!x.targets.empty() && Ops::onField(x.targets[0])) Ops::destroy(x, x.targets[0]);
        else Ops::log(x, "The target is gone.");
    }, [](const EffectContext& x) { return !otherSpellTraps(x, 0).empty() || !otherSpellTraps(x, 1).empty(); });
    e->withTags(TAG_DESTROY);
    e->withActivation(chooseTarget("Choose a Spell/Trap to destroy", [](EffectContext& x) {
        return bothSides(otherSpellTraps(x, opp(x)), otherSpellTraps(x, me(x)));
    }));
}

void cosmicCyclone(const CardPtr& c) {
    auto e = quickSpell(c, "Pay 1000 LP; banish 1 Spell/Trap on the field.", [](EffectContext& x) {
        if (!x.targets.empty() && Ops::onField(x.targets[0])) Ops::banish(x, x.targets[0]);
        else Ops::log(x, "The target is gone.");
    }, [](const EffectContext& x) {
        return x.players[me(x)]->getLP() > 1000 && (!otherSpellTraps(x, 0).empty() || !otherSpellTraps(x, 1).empty());
    });
    e->withActivation([](EffectContext& x) {
        CardPtr t = Ops::pick(x, me(x), "Choose a Spell/Trap to banish", bothSides(otherSpellTraps(x, opp(x)), otherSpellTraps(x, me(x))), true);
        if (!t || !Ops::payLP(x, me(x), 1000)) return false;
        x.targets = {t};
        return true;
    });
}

void twinTwisters(const CardPtr& c) {
    auto e = quickSpell(c, "Discard 1 card; destroy up to 2 Spells/Traps on the field.", [](EffectContext& x) {
        for (auto& t : x.targets) if (Ops::onField(t)) Ops::destroy(x, t);
    }, [](const EffectContext& x) {
        return !Ops::hand(x, me(x)).empty() && (!otherSpellTraps(x, 0).empty() || !otherSpellTraps(x, 1).empty());
    });
    e->withTags(TAG_DESTROY);
    e->withActivation([](EffectContext& x) {
        CardPtr d = Ops::pick(x, me(x), "Choose a card to discard", Ops::hand(x, me(x)), true);
        if (!d) return false;
        auto chosen = Ops::pickUpTo(x, me(x), "Choose a Spell/Trap to destroy",
                                    bothSides(otherSpellTraps(x, opp(x)), otherSpellTraps(x, me(x))), 2);
        if (chosen.empty()) return false;
        Ops::discard(x, me(x), d);
        x.targets = chosen;
        return true;
    });
}

void lightningStorm(const CardPtr& c) {
    normalSpell(c, "If you control no other Spell/Trap: destroy all opponent's Attack Position monsters, or all their Spells/Traps.",
        [](EffectContext& x) {
            int mode = Ops::pickIndex(x, me(x), "Lightning Storm: choose an effect",
                                      {"Destroy all your opponent's Attack Position monsters", "Destroy all your opponent's Spells/Traps"});
            if (mode == 0) {
                for (auto& m : Ops::monstersOnField(x, opp(x), true)) if (isAttackPosition(x, m)) Ops::destroy(x, m);
            } else {
                for (auto& k : Ops::spellTrapsOnField(x, opp(x))) Ops::destroy(x, k);
            }
        }, [](const EffectContext& x) {
            if (!otherSpellTraps(x, me(x)).empty()) return false;
            EffectContext& y = const_cast<EffectContext&>(x);
            for (auto& m : Ops::monstersOnField(x, opp(x), true)) if (isAttackPosition(y, m)) return true;
            return !Ops::spellTrapsOnField(x, opp(x)).empty();
        })->withTags(TAG_DESTROY);
}

void axeOfDespair(const CardPtr& c) {
    auto e = normalSpell(c, "Equip to a face-up monster you control; it gains 1000 ATK.", [](EffectContext& x) {
        if (x.targets.empty() || !Ops::onField(x.targets[0]) || !x.source) return;
        auto m = Ops::asMonster(x.targets[0]);
        if (!m) return;
        m->addEquipBonus(x.source, 1000, 0);
        x.source->setEquippedTo(m);
        Ops::log(x, m->getName() + " gains 1000 ATK.");
    }, [](const EffectContext& x) { return !faceUpMonsters(x, me(x)).empty(); });
    e->withActivation(chooseTarget("Choose a monster to equip", [](EffectContext& x) { return faceUpMonsters(x, me(x)); }));
}

// ================================================================= TRAPS
void mirrorForce(const CardPtr& c) {
    trap(c, "When the opponent attacks: destroy all their Attack Position monsters.", [](EffectContext& x) {
        int attacker = x.event ? x.event->playerIdx : opp(x);
        for (auto& m : Ops::monstersOnField(x, attacker, true)) if (isAttackPosition(x, m)) Ops::destroy(x, m);
    }, oppAttacks)->withTags(TAG_DESTROY);
}

void sakuretsuArmor(const CardPtr& c) {
    trap(c, "When the opponent attacks: destroy the attacking monster.", [](EffectContext& x) {
        if (x.event && Ops::onField(x.event->card)) Ops::destroy(x, x.event->card);
    }, oppAttacks)->withTags(TAG_DESTROY);
}

void magicCylinder(const CardPtr& c) {
    trap(c, "When the opponent attacks: negate the attack, then inflict damage equal to the attacker's ATK.", [](EffectContext& x) {
        if (!x.event) return;
        x.event->negated = true;
        Ops::damage(x, x.event->playerIdx, atkOf(x.event->card));
    }, oppAttacks);
}

void trapHole(const CardPtr& c) {
    trap(c, "When the opponent Normal/Flip Summons a monster with 1000+ ATK: destroy it.", [](EffectContext& x) {
        if (x.event && Ops::onField(x.event->card)) Ops::destroy(x, x.event->card);
    }, [](const EffectContext& x) {
        return oppSummons(x) && (x.event->type == EventType::NORMAL_SUMMON || x.event->type == EventType::FLIP_SUMMON) &&
               atkOf(x.event->card) >= 1000;
    })->withTags(TAG_DESTROY);
}

void bottomlessTrapHole(const CardPtr& c) {
    trap(c, "When the opponent summons a monster with 1500+ ATK: destroy and banish it.", [](EffectContext& x) {
        if (x.event && Ops::onField(x.event->card)) Ops::banish(x, x.event->card);
    }, [](const EffectContext& x) { return oppSummons(x) && atkOf(x.event->card) >= 1500; })->withTags(TAG_DESTROY);
}

void torrentialTribute(const CardPtr& c) {
    trap(c, "When a monster is summoned: destroy all monsters on the field.", [](EffectContext& x) {
        for (int p : {opp(x), me(x)}) for (auto& m : Ops::monstersOnField(x, p)) Ops::destroy(x, m);
    }, [](const EffectContext& x) { return x.event && isSummonEvent(x.event->type) && Ops::onField(x.event->card); })
        ->withTags(TAG_DESTROY);
}

void ringOfDestruction(const CardPtr& c) {
    auto e = trap(c, "Destroy 1 face-up monster; both players take damage equal to its ATK.", [](EffectContext& x) {
        if (x.targets.empty() || !Ops::onField(x.targets[0])) return;
        int atk = atkOf(x.targets[0]);
        if (Ops::destroy(x, x.targets[0])) {
            Ops::damage(x, 0, atk);
            Ops::damage(x, 1, atk);
        }
    }, [](const EffectContext& x) { return !faceUpMonsters(x, 0).empty() || !faceUpMonsters(x, 1).empty(); });
    e->withTags(TAG_DESTROY);
    e->withActivation(chooseTarget("Choose a face-up monster to destroy", [](EffectContext& x) {
        return bothSides(faceUpMonsters(x, opp(x)), faceUpMonsters(x, me(x)));
    }));
}

void compulsoryEvacuation(const CardPtr& c) {
    auto e = trap(c, "Return 1 monster on the field to the hand.", [](EffectContext& x) {
        if (!x.targets.empty() && Ops::onField(x.targets[0])) Ops::returnToHand(x, x.targets[0]);
    }, [](const EffectContext& x) { return !Ops::monstersOnField(x, 0).empty() || !Ops::monstersOnField(x, 1).empty(); });
    e->withActivation(chooseTarget("Choose a monster to return to the hand", [](EffectContext& x) {
        return bothSides(Ops::monstersOnField(x, opp(x)), Ops::monstersOnField(x, me(x)));
    }));
}

void dustTornado(const CardPtr& c) {
    auto e = trap(c, "Destroy 1 Spell/Trap your opponent controls.", [](EffectContext& x) {
        if (!x.targets.empty() && Ops::onField(x.targets[0])) Ops::destroy(x, x.targets[0]);
    }, [](const EffectContext& x) { return !otherSpellTraps(x, opp(x)).empty(); });
    e->withTags(TAG_DESTROY);
    e->withActivation(chooseTarget("Choose a Spell/Trap to destroy", [](EffectContext& x) { return otherSpellTraps(x, opp(x)); }));
}

// Shared by the "negate a summon / negate an activation" counter traps
void negateSummonOrLink(EffectContext& x, bool destroyLinkSource) {
    if (x.linkIndex > 0) {                       // responded to another chain link
        const ChainLink* l = respondedLink(x);
        CardPtr src = l ? l->source : nullptr;
        negateRespondedLink(x);
        if (destroyLinkSource && src && Ops::onField(src) && Ops::isMonster(src)) Ops::destroy(x, src);
    } else if (x.event && isSummonEvent(x.event->type)) {   // responded to a summon
        x.event->negated = true;
        if (Ops::onField(x.event->card)) Ops::destroy(x, x.event->card);
    }
}

void solemnJudgment(const CardPtr& c) {
    auto e = trap(c, "Pay half your LP: negate a summon, or the activation of a Spell/Trap (and destroy it).",
        [](EffectContext& x) { negateSummonOrLink(x, false); },
        [](const EffectContext& x) {
            if (x.players[me(x)]->getLP() < 2) return false;
            const ChainLink* l = oppLink(x);
            if (l) return l->source && isSpellOrTrap(l->source);
            return oppSummons(x);
        }, 3);
    e->withActivation([](EffectContext& x) { return Ops::payLP(x, me(x), x.players[me(x)]->getLP() / 2); });
}

void solemnStrike(const CardPtr& c) {
    auto e = trap(c, "Pay 1500 LP: negate a monster effect activation or a Special Summon (and destroy that monster).",
        [](EffectContext& x) { negateSummonOrLink(x, true); },
        [](const EffectContext& x) {
            if (x.players[me(x)]->getLP() <= 1500) return false;
            const ChainLink* l = oppLink(x);
            if (l) return l->source && Ops::isMonster(l->source);
            return oppSummons(x) && x.event->type == EventType::SPECIAL_SUMMON;
        }, 3);
    e->withActivation([](EffectContext& x) { return Ops::payLP(x, me(x), 1500); });
}

void solemnWarning(const CardPtr& c) {
    auto e = trap(c, "Pay 2000 LP: negate a summon, or an effect that Special Summons or searches (and destroy it).",
        [](EffectContext& x) { negateSummonOrLink(x, true); },
        [](const EffectContext& x) {
            if (x.players[me(x)]->getLP() <= 2000) return false;
            const ChainLink* l = oppLink(x);
            if (l) return (l->effect->getTags() & (TAG_SPECIAL_SUMMON | TAG_SEARCH)) != 0;
            return oppSummons(x);
        }, 3);
    e->withActivation([](EffectContext& x) { return Ops::payLP(x, me(x), 2000); });
}

void darkBribe(const CardPtr& c) {
    trap(c, "Negate a Spell/Trap activation by the opponent (and destroy it); the opponent draws 1 card.",
        [](EffectContext& x) {
            negateRespondedLink(x);
            Ops::draw(x, opp(x), 1);
        }, [](const EffectContext& x) {
            const ChainLink* l = oppLink(x);
            return l && l->source && isSpellOrTrap(l->source);
        }, 3);
}

void infiniteImpermanence(const CardPtr& c) {
    auto e = trap(c, "Negate the effects of 1 face-up monster your opponent controls until the end of the turn.",
        [](EffectContext& x) {
            if (x.targets.empty() || !Ops::onField(x.targets[0])) return;
            CardPtr t = x.targets[0];
            t->setEffectsNegated(true);
            Ops::log(x, "The effects of " + t->getName() + " are negated until the end of the turn.");
            for (int i = 0; i < x.linkIndex; ++i) {      // also negate its activation already on the chain
                if (x.chain->getLink(static_cast<size_t>(i)).source == t) x.chain->negateLink(static_cast<size_t>(i));
            }
        }, [](const EffectContext& x) { return !faceUpMonsters(x, opp(x)).empty(); });
    e->withActivation(chooseTarget("Choose an opponent's face-up monster to negate", [](EffectContext& x) { return faceUpMonsters(x, opp(x)); }));
}

// ================================================================= MONSTERS
void effectVeiler(const CardPtr& c) {
    auto e = handQuick(c, "Discard this card (opponent's Main Phase): negate the effects of 1 face-up monster they control.",
        [](EffectContext& x) {
            if (x.targets.empty() || !Ops::onField(x.targets[0])) return;
            CardPtr t = x.targets[0];
            t->setEffectsNegated(true);
            Ops::log(x, "The effects of " + t->getName() + " are negated until the end of the turn.");
            for (int i = 0; i < x.linkIndex; ++i) if (x.chain->getLink(static_cast<size_t>(i)).source == t) x.chain->negateLink(static_cast<size_t>(i));
        }, [](const EffectContext& x) {
            return x.turnPlayer != me(x) && isMainPhase(x) && !faceUpMonsters(x, opp(x)).empty();
        });
    e->withActivation([](EffectContext& x) {
        CardPtr t = Ops::pick(x, me(x), "Choose an opponent's face-up monster to negate", faceUpMonsters(x, opp(x)), true);
        if (!t) return false;
        Ops::discard(x, me(x), x.source);
        x.targets = {t};
        return true;
    });
}

constexpr int ASH_MASK = TAG_SEARCH | TAG_SS_FROM_DECK | TAG_DECK_TO_GY;

void ashBlossom(const CardPtr& c) {
    auto e = handQuick(c, "Discard this card: negate an opponent's effect that searches, Special Summons from the Deck, or sends from the Deck to the GY.",
        [](EffectContext& x) { negateRespondedLink(x); },
        [](const EffectContext& x) {
            const ChainLink* l = oppLink(x);
            return l && (l->effect->getTags() & ASH_MASK) != 0;
        });
    e->withActivation([](EffectContext& x) { Ops::discard(x, me(x), x.source); return true; });
}

void ghostOgre(const CardPtr& c) {
    auto e = handQuick(c, "Discard this card: destroy the card on the field whose effect your opponent just activated.",
        [](EffectContext& x) {
            const ChainLink* l = respondedLink(x);
            CardPtr src = l ? l->source : nullptr;
            if (src && Ops::onField(src)) Ops::destroy(x, src);
        }, [](const EffectContext& x) {
            const ChainLink* l = oppLink(x);
            return l && l->source && Ops::onField(l->source);
        });
    e->withActivation([](EffectContext& x) { Ops::discard(x, me(x), x.source); return true; });
}

void ghostBelle(const CardPtr& c) {
    auto e = handQuick(c, "Discard this card: negate an opponent's effect that uses the Graveyard and banish that card.",
        [](EffectContext& x) {
            const ChainLink* l = respondedLink(x);
            CardPtr src = l ? l->source : nullptr;
            negateRespondedLink(x);
            if (src && src->getLocation().type == LocationType::GRAVEYARD) Ops::banish(x, src);
        }, [](const EffectContext& x) {
            const ChainLink* l = oppLink(x);
            return l && ((l->effect->getTags() & TAG_GRAVE) != 0 ||
                         (l->source && l->source->getLocation().type == LocationType::GRAVEYARD));
        });
    e->withActivation([](EffectContext& x) { Ops::discard(x, me(x), x.source); return true; });
}

void ddCrow(const CardPtr& c) {
    auto e = handQuick(c, "Discard this card: banish 1 card from your opponent's Graveyard.",
        [](EffectContext& x) {
            if (!x.targets.empty() && x.targets[0]->getLocation().type == LocationType::GRAVEYARD) Ops::banish(x, x.targets[0]);
        }, [](const EffectContext& x) { return !Ops::graveyard(x, opp(x)).empty(); });
    e->withActivation([](EffectContext& x) {
        CardPtr t = Ops::pick(x, me(x), "Choose a card in your opponent's Graveyard to banish", Ops::graveyard(x, opp(x)), true);
        if (!t) return false;
        Ops::discard(x, me(x), x.source);
        x.targets = {t};
        return true;
    });
}

void kuriboh(const CardPtr& c) {
    auto e = handQuick(c, "Discard this card when the opponent attacks: you take no battle damage from that battle.",
        [](EffectContext& x) {
            if (x.event) x.event->protectedPlayer = me(x);
            Ops::log(x, x.players[me(x)]->getName() + " will take no battle damage from this battle.");
        }, oppAttacks);
    e->withActivation([](EffectContext& x) { Ops::discard(x, me(x), x.source); return true; });
}

void cyberDragon(const CardPtr& c) {
    auto e = add(c, "If the opponent controls a monster and you control none: Special Summon this card from your hand.",
        EffectType::IGNITION, 1,
        [](EffectContext& x) {
            if (x.source && x.source->getLocation().type == LocationType::HAND) Ops::specialSummon(x, me(x), x.source);
        }, [](const EffectContext& x) {
            return Ops::monstersOnField(x, me(x)).empty() && !Ops::monstersOnField(x, opp(x)).empty() &&
                   Ops::freeMonsterZones(x, me(x)) > 0;
        });
    e->withZones(Z_HAND).withTags(TAG_SPECIAL_SUMMON);
}

bool lightMonsterWithAtkAtMost(const CardPtr& k, int atk) { return Ops::isMonster(k) && atkOf(k) <= atk; }

void sangan(const CardPtr& c) {
    auto e = add(c, "When sent from the field to the GY: add 1 monster with 1500 or less ATK from your Deck to your hand.",
        EffectType::TRIGGER, 1,
        [](EffectContext& x) {
            auto pool = Ops::filter(Ops::deck(x, me(x)), [](const CardPtr& k) { return lightMonsterWithAtkAtMost(k, 1500); });
            Ops::addToHand(x, me(x), Ops::pick(x, me(x), "Choose a monster to add to your hand", pool));
        }, [](const EffectContext& x) {
            return x.event && x.event->card == x.source && x.event->from.isFieldLocation() &&
                   !Ops::filter(Ops::deck(x, me(x)), [](const CardPtr& k) { return lightMonsterWithAtkAtMost(k, 1500); }).empty();
        });
    e->withZones(Z_GRAVE).withTrigger(EventType::SENT_TO_GY).withTags(TAG_SEARCH);
}

void witchOfTheBlackForest(const CardPtr& c) {
    auto okCard = [](const CardPtr& k) { return Ops::isMonster(k) && defOf(k) <= 1500; };
    auto e = add(c, "When sent from the field to the GY: add 1 monster with 1500 or less DEF from your Deck to your hand.",
        EffectType::TRIGGER, 1,
        [okCard](EffectContext& x) {
            Ops::addToHand(x, me(x), Ops::pick(x, me(x), "Choose a monster to add to your hand", Ops::filter(Ops::deck(x, me(x)), okCard)));
        }, [okCard](const EffectContext& x) {
            return x.event && x.event->card == x.source && x.event->from.isFieldLocation() &&
                   !Ops::filter(Ops::deck(x, me(x)), okCard).empty();
        });
    e->withZones(Z_GRAVE).withTrigger(EventType::SENT_TO_GY).withTags(TAG_SEARCH);
}

void mysticTomato(const CardPtr& c) {
    auto dark = [](const CardPtr& k) {
        auto m = Ops::asMonster(k);
        return m && m->getAttribute() == Attribute::DARK && m->getAtk() <= 1500;
    };
    auto e = add(c, "When destroyed by battle: Special Summon 1 DARK monster with 1500 or less ATK from your Deck.",
        EffectType::TRIGGER, 1,
        [dark](EffectContext& x) {
            CardPtr t = Ops::pick(x, me(x), "Choose a DARK monster to Special Summon", Ops::filter(Ops::deck(x, me(x)), dark));
            if (!t) return;
            Ops::specialSummon(x, me(x), t);
            x.players[me(x)]->shuffleDeck();
        }, [dark](const EffectContext& x) {
            return x.event && x.event->card == x.source && x.event->byBattle && Ops::freeMonsterZones(x, me(x)) > 0 &&
                   !Ops::filter(Ops::deck(x, me(x)), dark).empty();
        });
    e->withZones(Z_GRAVE).withTrigger(EventType::SENT_TO_GY).withTags(TAG_SPECIAL_SUMMON | TAG_SS_FROM_DECK);
}

void manEaterBug(const CardPtr& c) {
    auto e = add(c, "FLIP: destroy 1 monster on the field.", EffectType::TRIGGER, 1,
        [](EffectContext& x) {
            if (!x.targets.empty() && Ops::onField(x.targets[0])) Ops::destroy(x, x.targets[0]);
        }, [](const EffectContext& x) {
            return x.event && x.event->card == x.source &&
                   (!Ops::monstersOnField(x, 0).empty() || !Ops::monstersOnField(x, 1).empty());
        });
    e->withZones(Z_MONSTER).withTrigger(EventType::FLIPPED).withTags(TAG_DESTROY);
    e->withActivation(chooseTarget("Choose a monster to destroy", [](EffectContext& x) {
        return bothSides(Ops::monstersOnField(x, opp(x)), Ops::monstersOnField(x, me(x)));
    }));
}

void gravekeepersSpy(const CardPtr& c) {
    auto gk = [](const CardPtr& k) {
        return Ops::isMonster(k) && k->getName().rfind("Gravekeeper's", 0) == 0 && atkOf(k) <= 1500;
    };
    auto e = add(c, "FLIP: Special Summon 1 \"Gravekeeper's\" monster with 1500 or less ATK from your Deck.", EffectType::TRIGGER, 1,
        [gk](EffectContext& x) {
            CardPtr t = Ops::pick(x, me(x), "Choose a Gravekeeper's monster to Special Summon", Ops::filter(Ops::deck(x, me(x)), gk));
            if (!t) return;
            Ops::specialSummon(x, me(x), t);
            x.players[me(x)]->shuffleDeck();
        }, [gk](const EffectContext& x) {
            return x.event && x.event->card == x.source && Ops::freeMonsterZones(x, me(x)) > 0 &&
                   !Ops::filter(Ops::deck(x, me(x)), gk).empty();
        });
    e->withZones(Z_MONSTER).withTrigger(EventType::FLIPPED).withTags(TAG_SPECIAL_SUMMON | TAG_SS_FROM_DECK);
}

void magicianOfFaith(const CardPtr& c) {
    auto spells = [](const CardPtr& k) { return k->getType() == CardType::SPELL; };
    auto e = add(c, "FLIP: add 1 Spell from your Graveyard to your hand.", EffectType::TRIGGER, 1,
        [spells](EffectContext& x) {
            Ops::addToHand(x, me(x), Ops::pick(x, me(x), "Choose a Spell to add to your hand", Ops::filter(Ops::graveyard(x, me(x)), spells)));
        }, [spells](const EffectContext& x) {
            return x.event && x.event->card == x.source && !Ops::filter(Ops::graveyard(x, me(x)), spells).empty();
        });
    e->withZones(Z_MONSTER).withTrigger(EventType::FLIPPED).withTags(TAG_GRAVE);
}

void jinzo(const CardPtr& c) {
    c->setNegatesTraps(true);   // continuous: no Trap Card can be activated while this card is face-up on the field
}

void registerAll() {
    static bool done = false;
    if (done) return;
    done = true;
    struct E { const char* name; Script fn; };
    const E table[] = {
        // Spells
        {"Pot of Greed", potOfGreed}, {"Upstart Goblin", upstartGoblin}, {"Pot of Desires", potOfDesires},
        {"Allure of Darkness", allureOfDarkness}, {"Raigeki", raigeki}, {"Dark Hole", darkHole},
        {"Harpie's Feather Duster", harpiesFeatherDuster}, {"Heavy Storm", heavyStorm}, {"Giant Trunade", giantTrunade},
        {"Lightning Vortex", lightningVortex}, {"Fissure", fissure}, {"Smashing Ground", smashingGround},
        {"Hammer Shot", hammerShot}, {"Card Destruction", cardDestruction}, {"Graceful Charity", gracefulCharity},
        {"Pot of Avarice", potOfAvarice}, {"Monster Reborn", monsterReborn}, {"Foolish Burial", foolishBurial},
        {"Terraforming", terraforming}, {"Reinforcement of the Army", reinforcementOfTheArmy}, {"Trade-In", tradeIn},
        {"One for One", oneForOne}, {"Emergency Teleport", emergencyTeleport}, {"Book of Moon", bookOfMoon},
        {"Mystical Space Typhoon", mysticalSpaceTyphoon}, {"Cosmic Cyclone", cosmicCyclone}, {"Twin Twisters", twinTwisters},
        {"Lightning Storm", lightningStorm}, {"Axe of Despair", axeOfDespair},
        // Traps
        {"Mirror Force", mirrorForce}, {"Sakuretsu Armor", sakuretsuArmor}, {"Magic Cylinder", magicCylinder},
        {"Trap Hole", trapHole}, {"Bottomless Trap Hole", bottomlessTrapHole}, {"Torrential Tribute", torrentialTribute},
        {"Ring of Destruction", ringOfDestruction}, {"Compulsory Evacuation Device", compulsoryEvacuation},
        {"Dust Tornado", dustTornado}, {"Solemn Judgment", solemnJudgment}, {"Solemn Strike", solemnStrike},
        {"Solemn Warning", solemnWarning}, {"Dark Bribe", darkBribe}, {"Infinite Impermanence", infiniteImpermanence},
        // Monsters
        {"Effect Veiler", effectVeiler}, {"Ash Blossom & Joyous Spring", ashBlossom}, {"Ghost Ogre & Snow Rabbit", ghostOgre},
        {"Ghost Belle & Haunted Mansion", ghostBelle}, {"D.D. Crow", ddCrow}, {"Kuriboh", kuriboh},
        {"Cyber Dragon", cyberDragon}, {"Sangan", sangan}, {"Witch of the Black Forest", witchOfTheBlackForest},
        {"Mystic Tomato", mysticTomato}, {"Man-Eater Bug", manEaterBug}, {"Gravekeeper's Spy", gravekeepersSpy},
        {"Magician of Faith", magicianOfFaith}, {"Jinzo", jinzo},
    };
    for (const auto& e : table) registry()[e.name] = e.fn;
}

} // namespace

namespace CardScripts {

bool attach(const std::shared_ptr<Card>& card) {
    registerAll();
    auto it = registry().find(card->getName());
    if (it == registry().end()) return false;
    it->second(card);
    card->setScripted(true);
    return true;
}

bool hasScript(const std::string& cardName) {
    registerAll();
    return registry().count(cardName) > 0;
}

std::vector<std::string> scriptedNames() {
    registerAll();
    std::vector<std::string> v;
    for (const auto& kv : registry()) v.push_back(kv.first);
    return v;
}

} // namespace CardScripts

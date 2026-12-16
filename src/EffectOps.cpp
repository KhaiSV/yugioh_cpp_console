#include "EffectOps.h"
#include "ChainManager.h"
#include "CardMovementManager.h"
#include "Field.h"
#include "GameIO.h"
#include "Player.h"
#include <algorithm>

namespace Ops {

int opponentOf(int player) { return 1 - player; }

bool onField(const CardPtr& c) {
    return c && c->getLocation().isFieldLocation();
}

bool isMonster(const CardPtr& c) { return c && c->getType() == CardType::MONSTER; }

std::shared_ptr<MonsterCard> asMonster(const CardPtr& c) { return std::dynamic_pointer_cast<MonsterCard>(c); }

std::vector<CardPtr> monstersOnField(const EffectContext& ctx, int player, bool faceUpOnly) {
    std::vector<CardPtr> out;
    for (int i = 0; i < 5; ++i) {
        const MonsterSlot* s = ctx.field.getMMZSlot(player, i);
        if (s && !s->isEmpty() && (!faceUpOnly || s->getPosition() != BattlePosition::FACEDOWN_DEFENSE)) out.push_back(s->getCard());
    }
    for (int e = 0; e < 2; ++e) {
        if (ctx.field.getEMZController(e) != player) continue;
        const MonsterSlot* s = ctx.field.getEMZSlot(e);
        if (s && !s->isEmpty() && (!faceUpOnly || s->getPosition() != BattlePosition::FACEDOWN_DEFENSE)) out.push_back(s->getCard());
    }
    return out;
}

std::vector<CardPtr> spellTrapsOnField(const EffectContext& ctx, int player) {
    std::vector<CardPtr> out;
    for (int i = 0; i < 5; ++i) {
        const SpellTrapSlot* s = ctx.field.getSTZSlot(player, i);
        if (s && !s->isEmpty()) out.push_back(s->getCard());
    }
    if (auto f = ctx.field.getFieldSpell(player)) out.push_back(f);
    return out;
}

std::vector<CardPtr> cardsOnField(const EffectContext& ctx, int player) {
    auto a = monstersOnField(ctx, player);
    auto b = spellTrapsOnField(ctx, player);
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

std::vector<CardPtr> filter(const std::vector<CardPtr>& cards, const CardFilter& f) {
    std::vector<CardPtr> out;
    for (const auto& c : cards) if (f(c)) out.push_back(c);
    return out;
}

std::vector<CardPtr> hand(const EffectContext& ctx, int p) { return ctx.players[p]->getHand(); }
std::vector<CardPtr> graveyard(const EffectContext& ctx, int p) { return ctx.players[p]->getGraveyard(); }
std::vector<CardPtr> deck(const EffectContext& ctx, int p) { return ctx.players[p]->getMainDeck(); }

bool isFaceDownCard(const EffectContext& ctx, const CardPtr& c) {
    if (!c) return false;
    CardLocation loc = c->getLocation();
    if (loc.type == LocationType::MAIN_MONSTER_ZONE) {
        const MonsterSlot* s = ctx.field.getMMZSlot(loc.playerIdx, loc.zoneIdx);
        return s && s->getPosition() == BattlePosition::FACEDOWN_DEFENSE;
    }
    if (loc.type == LocationType::EXTRA_MONSTER_ZONE) {
        const MonsterSlot* s = ctx.field.getEMZSlot(loc.zoneIdx);
        return s && s->getPosition() == BattlePosition::FACEDOWN_DEFENSE;
    }
    if (loc.type == LocationType::SPELL_TRAP_ZONE) {
        const SpellTrapSlot* s = ctx.field.getSTZSlot(loc.playerIdx, loc.zoneIdx);
        return s && s->isFaceDown();
    }
    return false;
}

int freeMonsterZones(const EffectContext& ctx, int player) {
    int n = 0;
    for (int i = 0; i < 5; ++i) if (ctx.field.isMMZEmpty(player, i)) ++n;
    return n;
}

int freeSpellTrapZones(const EffectContext& ctx, int player) {
    int n = 0;
    for (int i = 0; i < 5; ++i) if (ctx.field.isSTZEmpty(player, i)) ++n;
    return n;
}

void log(EffectContext& ctx, const std::string& message) {
    if (ctx.io) ctx.io->log(message);
}

static std::string describe(const EffectContext& ctx, const CardPtr& c) {
    std::string s = c->getName();
    CardLocation loc = c->getLocation();
    if (loc.isFieldLocation()) {
        if (isFaceDownCard(ctx, c) && loc.playerIdx != -1) s = "[Set card]";
        s += " (P" + std::to_string(loc.playerIdx + 1) + " field)";
    } else if (loc.type == LocationType::GRAVEYARD) {
        s += " (P" + std::to_string(loc.playerIdx + 1) + " Graveyard)";
    } else if (loc.type == LocationType::HAND) {
        s += " (hand)";
    }
    return s;
}

int pickIndex(EffectContext& ctx, int chooser, const std::string& prompt, const std::vector<std::string>& options) {
    if (options.empty()) return -1;
    if (!ctx.io) return 0;
    return ctx.io->choose(chooser, prompt, options, false);
}

CardPtr pick(EffectContext& ctx, int chooser, const std::string& prompt, const std::vector<CardPtr>& options, bool optional) {
    if (options.empty()) return nullptr;
    if (!ctx.io) return options.front();
    std::vector<std::string> names;
    for (const auto& c : options) names.push_back(describe(ctx, c));
    int idx = ctx.io->choose(chooser, prompt, names, optional);
    if (idx < 0 || idx >= static_cast<int>(options.size())) return nullptr;
    return options[idx];
}

std::vector<CardPtr> pickUpTo(EffectContext& ctx, int chooser, const std::string& prompt, std::vector<CardPtr> options, int maxCount) {
    std::vector<CardPtr> chosen;
    while (static_cast<int>(chosen.size()) < maxCount && !options.empty()) {
        CardPtr c = pick(ctx, chooser, prompt + " (" + std::to_string(chosen.size()) + "/" + std::to_string(maxCount) + ")",
                         options, /*optional=*/true);
        if (!c) break;
        chosen.push_back(c);
        options.erase(std::find(options.begin(), options.end(), c));
    }
    return chosen;
}

static void raise(EffectContext& ctx, const GameEvent& ev) {
    if (ctx.io) ctx.io->queueEvent(ev);
}

static bool moveToGY(EffectContext& ctx, const CardPtr& c, const char* verb) {
    if (!c) return false;
    CardLocation from = c->getLocation();
    int owner = c->getOwner();
    auto res = CardMovementManager::sendToGraveyard(ctx.players, ctx.field, c);
    if (!res.success) return false;
    log(ctx, c->getName() + " was " + verb + ".");
    GameEvent ev;
    ev.type = EventType::SENT_TO_GY;
    ev.playerIdx = owner;
    ev.card = c;
    ev.from = from;
    raise(ctx, ev);
    return true;
}

bool destroy(EffectContext& ctx, const CardPtr& c) { return moveToGY(ctx, c, "destroyed"); }
bool sendToGY(EffectContext& ctx, const CardPtr& c) { return moveToGY(ctx, c, "sent to the Graveyard"); }

bool discard(EffectContext& ctx, int player, const CardPtr& c) {
    (void)player;
    return moveToGY(ctx, c, "discarded");
}

bool banish(EffectContext& ctx, const CardPtr& c, bool faceDown) {
    if (!c) return false;
    auto res = CardMovementManager::banish(ctx.players, ctx.field, c, faceDown);
    if (res.success) log(ctx, c->getName() + " was banished" + (faceDown ? " face-down." : "."));
    return res.success;
}

bool returnToHand(EffectContext& ctx, const CardPtr& c) {
    if (!c) return false;
    auto res = CardMovementManager::returnToHand(ctx.players, ctx.field, c);
    if (res.success) log(ctx, c->getName() + " was returned to the hand.");
    return res.success;
}

bool returnToDeck(EffectContext& ctx, const CardPtr& c) {
    if (!c) return false;
    auto res = CardMovementManager::returnToDeck(ctx.players, ctx.field, c, DeckPlacement::SHUFFLE);
    if (res.success) log(ctx, c->getName() + " was returned to the Deck.");
    return res.success;
}

int draw(EffectContext& ctx, int player, int count) {
    Player& p = *ctx.players[player];
    size_t before = p.getHand().size();
    bool ok = p.draw(count);
    int drawn = static_cast<int>(p.getHand().size() - before);
    log(ctx, p.getName() + " drew " + std::to_string(drawn) + " card(s).");
    if (!ok && ctx.io) ctx.io->declareLoss(player, p.getName() + " cannot draw from an empty Deck");
    return drawn;
}

bool addToHand(EffectContext& ctx, int player, const CardPtr& c) {
    if (!c) return false;
    bool fromDeck = c->getLocation().type == LocationType::MAIN_DECK;
    // Move it with the card's own owner semantics, then make sure it is in `player`'s hand
    auto res = CardMovementManager::returnToHand(ctx.players, ctx.field, c);
    if (!res.success) return false;
    if (fromDeck) ctx.players[c->getOwner()]->shuffleDeck();
    log(ctx, ctx.players[player]->getName() + " added " + c->getName() + " to the hand.");
    return true;
}

bool specialSummon(EffectContext& ctx, int player, const CardPtr& c, BattlePosition pos) {
    auto m = asMonster(c);
    if (!m) return false;
    std::vector<int> freeZones;
    for (int i = 0; i < 5; ++i) if (ctx.field.isMMZEmpty(player, i)) freeZones.push_back(i);
    if (freeZones.empty()) return false;
    int zone = freeZones[0];
    if (freeZones.size() > 1 && ctx.io) {   // let the player decide where the monster goes
        std::vector<std::string> labels;
        for (int z : freeZones) labels.push_back("Main Monster Zone " + std::to_string(z + 1));
        int pick = ctx.io->choose(player, "Special Summon \"" + c->getName() + "\" to which zone? (1 = leftmost on your side)", labels, false);
        if (pick >= 0 && pick < static_cast<int>(freeZones.size())) zone = freeZones[pick];
    }
    CardLocation dest(LocationType::MAIN_MONSTER_ZONE, player, zone);
    auto res = CardMovementManager::moveCard(ctx.players, ctx.field, c, dest, DeckPlacement::SHUFFLE, pos, false, ctx.turnCount);
    if (!res.success) return false;
    log(ctx, ctx.players[player]->getName() + " Special Summoned " + c->getName() + " to Main Monster Zone " + std::to_string(zone + 1) + ".");
    GameEvent ev;
    ev.type = EventType::SPECIAL_SUMMON;
    ev.playerIdx = player;
    ev.card = c;
    raise(ctx, ev);
    return true;
}

void damage(EffectContext& ctx, int player, int amount) {
    if (amount <= 0) return;
    ctx.players[player]->modifyLP(-amount);
    log(ctx, ctx.players[player]->getName() + " takes " + std::to_string(amount) + " damage! (LP " +
              std::to_string(ctx.players[player]->getLP()) + ")");
}

void gainLP(EffectContext& ctx, int player, int amount) {
    if (amount <= 0) return;
    ctx.players[player]->modifyLP(amount);
    log(ctx, ctx.players[player]->getName() + " gains " + std::to_string(amount) + " LP. (LP " +
              std::to_string(ctx.players[player]->getLP()) + ")");
}

bool payLP(EffectContext& ctx, int player, int amount) {
    if (ctx.players[player]->getLP() < amount) return false;   // the game never lets you pay your last LP away
    ctx.players[player]->modifyLP(-amount);
    log(ctx, ctx.players[player]->getName() + " pays " + std::to_string(amount) + " LP.");
    return true;
}

} // namespace Ops

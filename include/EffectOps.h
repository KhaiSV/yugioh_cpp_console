#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "Effect.h"
#include "Card.h"
#include "MonsterCard.h"

// Building blocks used by card scripts (destroy, draw, search, summon, pay LP, choose targets...).
// [Design pattern] Facade (+ utility/helper library).
// A small, script-friendly vocabulary (destroy, draw, search, specialSummon, payLP...) that hides Field, Player,
// CardMovementManager and GameIO details from the card scripts, which therefore stay short and declarative.
namespace Ops {
using CardPtr = std::shared_ptr<Card>;
using CardFilter = std::function<bool(const CardPtr&)>;

// ---- queries
std::vector<CardPtr> monstersOnField(const EffectContext& ctx, int player, bool faceUpOnly = false);
std::vector<CardPtr> spellTrapsOnField(const EffectContext& ctx, int player);      // includes the Field Zone
std::vector<CardPtr> cardsOnField(const EffectContext& ctx, int player);
std::vector<CardPtr> filter(const std::vector<CardPtr>& cards, const CardFilter& f);
std::vector<CardPtr> hand(const EffectContext& ctx, int player);
std::vector<CardPtr> graveyard(const EffectContext& ctx, int player);
std::vector<CardPtr> deck(const EffectContext& ctx, int player);

bool onField(const CardPtr& c);
bool isMonster(const CardPtr& c);
std::shared_ptr<MonsterCard> asMonster(const CardPtr& c);
bool isFaceDownCard(const EffectContext& ctx, const CardPtr& c);   // set S/T or face-down monster
int freeMonsterZones(const EffectContext& ctx, int player);
int freeSpellTrapZones(const EffectContext& ctx, int player);
int opponentOf(int player);

// ---- choices (fall back to the first option when no GameIO is attached, e.g. in simple tests)
CardPtr pick(EffectContext& ctx, int chooser, const std::string& prompt, const std::vector<CardPtr>& options, bool optional = false);
std::vector<CardPtr> pickUpTo(EffectContext& ctx, int chooser, const std::string& prompt, std::vector<CardPtr> options, int maxCount);
int pickIndex(EffectContext& ctx, int chooser, const std::string& prompt, const std::vector<std::string>& options);
void log(EffectContext& ctx, const std::string& message);

// ---- actions
bool destroy(EffectContext& ctx, const CardPtr& c);
bool sendToGY(EffectContext& ctx, const CardPtr& c);
bool banish(EffectContext& ctx, const CardPtr& c, bool faceDown = false);
bool returnToHand(EffectContext& ctx, const CardPtr& c);
bool returnToDeck(EffectContext& ctx, const CardPtr& c);
bool discard(EffectContext& ctx, int player, const CardPtr& c);
int draw(EffectContext& ctx, int player, int count);
bool addToHand(EffectContext& ctx, int player, const CardPtr& c);          // from deck / GY / banished; shuffles if from deck
bool specialSummon(EffectContext& ctx, int player, const CardPtr& c, BattlePosition pos = BattlePosition::FACEUP_ATTACK);
void damage(EffectContext& ctx, int player, int amount);
void gainLP(EffectContext& ctx, int player, int amount);
bool payLP(EffectContext& ctx, int player, int amount);                    // false if the player can't pay
}

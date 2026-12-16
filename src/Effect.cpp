#include "Effect.h"
#include <map>

namespace {
// "name based" once-per-turn bookkeeping: key + player -> last turn it was used
std::map<std::string, int>& usage() {
// [Design pattern] Singleton (function-local static, lazily created): one shared table for once-per-turn bookkeeping.
    static std::map<std::string, int> u;
    return u;
}
std::string usageKey(const std::string& key, int player) { return key + "#" + std::to_string(player); }
}

Effect::Effect(std::string desc, EffectType t, int speed, EffectFunc resolveFunc, ConditionFunc condFunc)
    : description(desc), type(t), spellSpeed(speed), onResolve(resolveFunc), canActivate(condFunc) {
    if (!canActivate) {
        canActivate = [](const EffectContext&) { return true; };
    }
}

std::string Effect::getDescription() const { return description; }
EffectType Effect::getType() const { return type; }
int Effect::getSpellSpeed() const { return spellSpeed; }

void Effect::setSourceCard(std::shared_ptr<Card> card) {
    sourceCard = card;
}

std::shared_ptr<Card> Effect::getSourceCard() const {
    return sourceCard.lock();
}

bool Effect::checkCondition(const EffectContext& ctx) const {
    if (!oncePerTurnKey.empty()) {
        auto it = usage().find(usageKey(oncePerTurnKey, ctx.activatorIdx));
        if (it != usage().end() && it->second == ctx.turnCount) return false;
    }
    return canActivate(ctx);
}

bool Effect::activate(EffectContext& ctx) const {
    if (onActivate && !onActivate(ctx)) return false;
    if (!oncePerTurnKey.empty()) usage()[usageKey(oncePerTurnKey, ctx.activatorIdx)] = ctx.turnCount;
    return true;
}

void Effect::resolve(EffectContext& ctx) const {
    if (onResolve) {
        onResolve(ctx);
    }
}

void Effect::resetOncePerTurnUsage() { usage().clear(); }

#include "ChainManager.h"
#include "Card.h"
#include <iostream>

ChainManager::ChainManager() {}

void ChainManager::say(const std::string& msg) const {
    if (logger) logger(msg);
    else std::cout << msg << "\n";
}

bool ChainManager::isEmpty() const {
    return chainStack.empty();
}

int ChainManager::getCurrentSpellSpeed() const {
    if (chainStack.empty()) return 0;
    return chainStack.back().effect->getSpellSpeed();
}

size_t ChainManager::getStackSize() const {
    return chainStack.size();
}

bool ChainManager::canAddLink(std::shared_ptr<Effect> effect) const {
    if (!effect) return false;

    // Spell Speed 1 cannot chain to anything
    if (effect->getSpellSpeed() == 1 && !isEmpty()) {
        return false;
    }

    // Spell Speed must be >= the current Spell Speed to chain
    if (effect->getSpellSpeed() < getCurrentSpellSpeed()) {
        return false;
    }

    return true;
}

bool ChainManager::addLink(std::shared_ptr<Effect> effect, int activatorIdx,
                           std::vector<std::shared_ptr<Card>> targets,
                           std::shared_ptr<Card> source, GameEvent* event, bool ignoreSpeed) {
    if (!ignoreSpeed && !canAddLink(effect)) {
        return false;
    }
    chainStack.push_back({effect, activatorIdx, false, source, std::move(targets), event});
    say("[CHAIN] Chain Link " + std::to_string(chainStack.size()) + ": Player " + std::to_string(activatorIdx + 1) +
        " activates " + (source ? source->getName() + " - " : std::string()) + "'" + effect->getDescription() +
        "' (Speed " + std::to_string(effect->getSpellSpeed()) + ")");
    return true;
}

void ChainManager::negateLink(size_t index) {
    if (index < chainStack.size()) {
        chainStack[index].negated = true;
        say("[CHAIN] Chain Link " + std::to_string(index + 1) + " has been NEGATED!");
    }
}

void ChainManager::resolveChain(EffectContext baseCtx) {
    say("--- RESOLVING CHAIN ---");

    // Resolve backwards (LIFO). Copy the link: effects may not add links while resolving, but be safe.
    for (int i = static_cast<int>(chainStack.size()) - 1; i >= 0; --i) {
        ChainLink link = chainStack[i];
        say("Resolving Chain Link " + std::to_string(i + 1) + "...");

        bool negated = link.negated;
        // A monster whose effects were negated (e.g. by Effect Veiler) does nothing while on the field
        if (!negated && link.source && link.source->isEffectNegated() &&
            link.source->getType() == CardType::MONSTER && link.source->getLocation().isFieldLocation()) {
            negated = true;
        }

        if (negated) {
            say(" -> Effect is NEGATED! Nothing happens.");
        } else {
            baseCtx.activatorIdx = link.activatorIdx;
            baseCtx.chain = this;
            baseCtx.source = link.source;
            baseCtx.targets = link.targets;
            baseCtx.event = link.event;
            baseCtx.linkIndex = i;
            link.effect->resolve(baseCtx);
        }
        if (onLinkDone) onLinkDone(link, negated);
    }
    say("--- CHAIN RESOLUTION COMPLETE ---");
    clear();
}

void ChainManager::clear() {
    chainStack.clear();
}

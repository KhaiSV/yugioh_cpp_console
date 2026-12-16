#pragma once
#include <vector>
#include <memory>
#include <functional>
#include <string>
#include "Effect.h"

// [Design pattern] Command: one link = one effect activation packaged with everything needed to execute it later
// (effect, activator, chosen targets, source card, triggering event). The link is created when the effect is activated and
// executed only when the chain resolves.
struct ChainLink {
    std::shared_ptr<Effect> effect;
    int activatorIdx;
    bool negated;
    std::shared_ptr<Card> source = nullptr;                  // card whose effect this is
    std::vector<std::shared_ptr<Card>> targets;              // chosen at activation
    GameEvent* event = nullptr;                              // event it responds to (owned by the game loop)
};

// [Design pattern] Command stack (LIFO invoker) - links are resolved in reverse order, as Yu-Gi-Oh! chains work.
// [Design pattern] Observer via callbacks: setLogger() and setLinkDoneHook() let GameManager listen without ChainManager
// knowing about GameManager (no circular dependency).
class ChainManager {
private:
    std::vector<ChainLink> chainStack;
    std::function<void(const std::string&)> logger;                 // defaults to std::cout
    std::function<void(const ChainLink&, bool negated)> onLinkDone; // called after each link resolved / was negated

    void say(const std::string& msg) const;

public:
    ChainManager();

    bool isEmpty() const;
    int getCurrentSpellSpeed() const;
    size_t getStackSize() const;
    const ChainLink& getLink(size_t index) const { return chainStack[index]; }
    const ChainLink* topLink() const { return chainStack.empty() ? nullptr : &chainStack.back(); }

    void setLogger(std::function<void(const std::string&)> fn) { logger = std::move(fn); }
    void setLinkDoneHook(std::function<void(const ChainLink&, bool)> fn) { onLinkDone = std::move(fn); }

    // Checks if the effect's spell speed allows it to be chained to the current stack
    bool canAddLink(std::shared_ptr<Effect> effect) const;

    // Adds an effect to the chain
    bool addLink(std::shared_ptr<Effect> effect, int activatorIdx,
                 std::vector<std::shared_ptr<Card>> targets = {},
                 std::shared_ptr<Card> source = nullptr, GameEvent* event = nullptr,
                 bool ignoreSpeed = false);   // trigger effects of one event may all start a chain

    // Negates a specific link in the chain
    void negateLink(size_t index);

    // Resolves the chain in LIFO order (Backwards)
    void resolveChain(EffectContext baseCtx);

    void clear();
};

#pragma once
#include <string>
#include <vector>
#include "Event.h"

// What card scripts need from the outside world: asking a player to choose, logging, raising events.
// GameManager implements it for the console; the unit tests implement a scripted version.
// [Design pattern] Dependency Inversion / Interface segregation ("port").
// Card scripts (Effect, Ops, CardScripts) depend on this small abstract interface instead of on the console. GameManager is
// the real implementation (console UI) and test_effects.cpp supplies a scripted fake, so the effect engine can be tested
// without any UI. This is also the Strategy pattern for "how a player is asked to decide".
class GameIO {
public:
    virtual ~GameIO() = default;
    virtual void log(const std::string& message) = 0;
    // Returns the chosen option index, or -1 if `optional` and the player cancelled.
    virtual int choose(int playerIdx, const std::string& prompt, const std::vector<std::string>& options, bool optional) = 0;
    virtual bool confirm(int playerIdx, const std::string& prompt) = 0;
    // Events caused while a chain resolves (summons, cards sent to GY...) are processed after the chain ends.
    virtual void queueEvent(const GameEvent& ev) = 0;
    virtual void declareLoss(int playerIdx, const std::string& reason) = 0;
};

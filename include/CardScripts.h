#pragma once
#include <memory>
#include <string>
#include <vector>
#include "Card.h"

// Implemented card effects, looked up by card name. Cards without a script play as vanilla cards.
// [Design pattern] Registry + Factory-style injection.
// registerAll() fills a name -> script table (CardScripts.cpp, registry()); attach(card) looks the card up by name and
// gives it its Effect objects without changing the Card classes (open/closed principle: a new card is a new entry, not a
// new class).
namespace CardScripts {
// Adds the effects to `card` (if a script exists) and marks it as scripted. Returns true if one was attached.
bool attach(const std::shared_ptr<Card>& card);
bool hasScript(const std::string& cardName);
std::vector<std::string> scriptedNames();
}

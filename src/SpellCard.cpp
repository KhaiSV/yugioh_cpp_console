#include "SpellCard.h"

SpellCard::SpellCard(std::string name, std::string description, SpellType spellType, int owner)
    : Card(name, description, CardType::SPELL, owner), spellType(spellType) {}

SpellType SpellCard::getSpellType() const { return spellType; }

void SpellCard::printInfo() const {
    std::cout << "========================================\n";
    std::cout << name << " [Spell" << (race.empty() ? "" : "/" + race) << "]";
    if (cardId) std::cout << "  (ID " << cardId << ")";
    std::cout << "\n" << description << "\n========================================\n";
}

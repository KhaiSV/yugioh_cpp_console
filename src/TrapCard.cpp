#include "TrapCard.h"

TrapCard::TrapCard(std::string name, std::string description, TrapType trapType, int owner)
    : Card(name, description, CardType::TRAP, owner), trapType(trapType) {}

TrapType TrapCard::getTrapType() const { return trapType; }

void TrapCard::printInfo() const {
    std::cout << "========================================\n";
    std::cout << name << " [Trap" << (race.empty() ? "" : "/" + race) << "]";
    if (cardId) std::cout << "  (ID " << cardId << ")";
    std::cout << "\n" << description << "\n========================================\n";
}

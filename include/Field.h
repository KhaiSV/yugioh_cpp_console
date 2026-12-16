#pragma once
#include <array>
#include <vector>
#include <memory>
#include <string>
#include "Card.h"
#include "MonsterCard.h"
#include "MonsterSlot.h"
#include "SpellTrapSlot.h"
#include "CardLocation.h"

enum class ZoneType {
    MAIN_MONSTER,
    EXTRA_MONSTER,
    SPELL_TRAP,
    FIELD_SPELL
};

struct ZoneLocation {
    ZoneType type;
    int playerIndex; // 0 or 1. For EXTRA_MONSTER, index is 0 or 1
    int index;       // 0..4 for MMZ/STZ, 0..1 for EMZ

    bool operator==(const ZoneLocation& other) const {
        return type == other.type && playerIndex == other.playerIndex && index == other.index;
    }
};

// [Design pattern] Aggregate (Composite-like container): the Field owns every zone slot (MonsterSlot, SpellTrapSlot, field
// zones) and is the only way to reach them, so zone rules (Extra Monster Zone, Link arrows) stay in one place.
class Field {
private:
    std::array<std::array<MonsterSlot, 5>, 2> mainMonsterZones;
    std::array<MonsterSlot, 2> extraMonsterZones;
    std::array<int, 2> emzControllers; // -1 if empty/neutral, 0 or 1

    std::array<std::array<SpellTrapSlot, 5>, 2> spellTrapZones;
    std::array<std::shared_ptr<Card>, 2> fieldZones; // Field Spell Zones (1 per player)

public:
    Field();

    bool isMMZEmpty(int playerIdx, int zoneIdx) const;
    bool isEMZEmpty(int emzIdx) const;
    int getEMZController(int emzIdx) const;
    bool isSTZEmpty(int playerIdx, int zoneIdx) const;
    bool isFieldSpellEmpty(int playerIdx) const;

    // Master Rule 5 zone validation
    bool canPlayerUseEMZ(int playerIdx, int emzIdx) const;
    bool isMMZPointedToByLink(int playerIdx, int zoneIdx) const;

    std::vector<ZoneLocation> getAvailableSummonZones(int playerIdx, MonsterCategory category, bool fromExtraDeck) const;

    // Monster placement
    bool placeMonster(int playerIdx, ZoneLocation loc, std::shared_ptr<MonsterCard> card,
                      BattlePosition pos, int currentTurn,
                      const std::vector<std::shared_ptr<Card>>& materials = {});
    std::shared_ptr<MonsterCard> removeMonster(ZoneLocation loc);

    MonsterSlot* getMonsterSlot(ZoneLocation loc);
    const MonsterSlot* getMonsterSlot(ZoneLocation loc) const;

    MonsterSlot* getMMZSlot(int playerIdx, int zoneIdx);
    const MonsterSlot* getMMZSlot(int playerIdx, int zoneIdx) const;

    MonsterSlot* getEMZSlot(int emzIdx);
    const MonsterSlot* getEMZSlot(int emzIdx) const;

    // Spell / Trap & Pendulum
    bool placeSpellTrap(int playerIdx, int zoneIdx, std::shared_ptr<Card> card, bool isSet = false);
    bool placePendulum(int playerIdx, int zoneIdx, std::shared_ptr<Card> card);
    std::shared_ptr<Card> removeSpellTrap(int playerIdx, int zoneIdx);
    SpellTrapSlot* getSTZSlot(int playerIdx, int zoneIdx);
    const SpellTrapSlot* getSTZSlot(int playerIdx, int zoneIdx) const;

    // Field Spell
    bool placeFieldSpell(int playerIdx, std::shared_ptr<Card> card);
    std::shared_ptr<Card> removeFieldSpell(int playerIdx);
    std::shared_ptr<Card> getFieldSpell(int playerIdx) const;

    // Generic CardLocation queries & removal
    std::shared_ptr<Card> removeCardFromLocation(const CardLocation& loc);
    bool isLocationEmpty(const CardLocation& loc) const;

    // Turn upkeep
    void resetTurnFlags();

    // Field Display for Windows Console
    void printField(const std::string& p0Name, const std::string& p1Name, int p0LP, int p1LP) const;

private:
    int playerMMZToColumn(int playerIdx, int zoneIdx) const;
    int columnToPlayerMMZ(int playerIdx, int column) const;
};

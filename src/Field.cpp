#include "Field.h"
#include <iostream>
#include <iomanip>

Field::Field() {
    emzControllers[0] = -1;
    emzControllers[1] = -1;
    fieldZones[0] = nullptr;
    fieldZones[1] = nullptr;
}

int Field::playerMMZToColumn(int playerIdx, int zoneIdx) const {
    if (playerIdx == 0) return zoneIdx;
    return 4 - zoneIdx;
}

int Field::columnToPlayerMMZ(int playerIdx, int column) const {
    if (playerIdx == 0) return column;
    return 4 - column;
}

bool Field::isMMZEmpty(int playerIdx, int zoneIdx) const {
    if (playerIdx < 0 || playerIdx > 1 || zoneIdx < 0 || zoneIdx > 4) return false;
    return mainMonsterZones[playerIdx][zoneIdx].isEmpty();
}

bool Field::isEMZEmpty(int emzIdx) const {
    if (emzIdx < 0 || emzIdx > 1) return false;
    return extraMonsterZones[emzIdx].isEmpty();
}

int Field::getEMZController(int emzIdx) const {
    if (emzIdx < 0 || emzIdx > 1) return -1;
    return emzControllers[emzIdx];
}

bool Field::isSTZEmpty(int playerIdx, int zoneIdx) const {
    if (playerIdx < 0 || playerIdx > 1 || zoneIdx < 0 || zoneIdx > 4) return false;
    return spellTrapZones[playerIdx][zoneIdx].isEmpty();
}

bool Field::isFieldSpellEmpty(int playerIdx) const {
    if (playerIdx < 0 || playerIdx > 1) return false;
    return fieldZones[playerIdx] == nullptr;
}

bool Field::canPlayerUseEMZ(int playerIdx, int emzIdx) const {
    if (emzIdx < 0 || emzIdx > 1 || !isEMZEmpty(emzIdx)) return false;

    int otherEMZ = 1 - emzIdx;
    if (emzControllers[otherEMZ] == playerIdx) {
        return false;
    }
    return true;
}

bool Field::isMMZPointedToByLink(int playerIdx, int zoneIdx) const {
    if (playerIdx < 0 || playerIdx > 1 || zoneIdx < 0 || zoneIdx > 4) return false;
    int col = playerMMZToColumn(playerIdx, zoneIdx);

    // 1 & 2. Link Monsters in the Extra Monster Zones (EMZ 0 sits above column 1, EMZ 1 above column 3).
    // Arrows are written from the CONTROLLER's point of view:
    //   BOTTOM_* points at the controller's own MMZ row, TOP_* points at the other player's row.
    //   "Left" is display-left for player 0 but display-right for player 1 (their view is rotated 180 deg).
    for (int e = 0; e < 2; ++e) {
        if (extraMonsterZones[e].isEmpty()) continue;
        auto linkCard = extraMonsterZones[e].getCard();
        if (!linkCard || linkCard->getCategory() != MonsterCategory::LINK) continue;
        int ctrl = emzControllers[e];
        if (ctrl != 0 && ctrl != 1) continue;

        int emzCol = (e == 0) ? 1 : 3;
        int leftCol  = emzCol + (ctrl == 0 ? -1 : 1);
        int rightCol = emzCol + (ctrl == 0 ? 1 : -1);
        bool ownRow = (playerIdx == ctrl);

        int arrowLeft   = ownRow ? LinkArrow::BOTTOM_LEFT  : LinkArrow::TOP_LEFT;
        int arrowMiddle = ownRow ? LinkArrow::BOTTOM       : LinkArrow::TOP;
        int arrowRight  = ownRow ? LinkArrow::BOTTOM_RIGHT : LinkArrow::TOP_RIGHT;

        if (col == leftCol  && linkCard->hasLinkArrow(arrowLeft))   return true;
        if (col == emzCol   && linkCard->hasLinkArrow(arrowMiddle)) return true;
        if (col == rightCol && linkCard->hasLinkArrow(arrowRight))  return true;
    }

    // 3. Check adjacent MMZs of the SAME player
    if (zoneIdx > 0 && !mainMonsterZones[playerIdx][zoneIdx - 1].isEmpty()) {
        auto card = mainMonsterZones[playerIdx][zoneIdx - 1].getCard();
        if (card && card->getCategory() == MonsterCategory::LINK && card->hasLinkArrow(LinkArrow::RIGHT)) {
            return true;
        }
    }
    if (zoneIdx < 4 && !mainMonsterZones[playerIdx][zoneIdx + 1].isEmpty()) {
        auto card = mainMonsterZones[playerIdx][zoneIdx + 1].getCard();
        if (card && card->getCategory() == MonsterCategory::LINK && card->hasLinkArrow(LinkArrow::LEFT)) {
            return true;
        }
    }

    return false;
}

std::vector<ZoneLocation> Field::getAvailableSummonZones(int playerIdx, MonsterCategory category, bool fromExtraDeck) const {
    std::vector<ZoneLocation> zones;

    if (!fromExtraDeck) {
        for (int i = 0; i < 5; ++i) {
            if (isMMZEmpty(playerIdx, i)) {
                zones.push_back({ZoneType::MAIN_MONSTER, playerIdx, i});
            }
        }
    } else {
        if (category == MonsterCategory::LINK || category == MonsterCategory::PENDULUM) {
            for (int e = 0; e < 2; ++e) {
                if (canPlayerUseEMZ(playerIdx, e)) {
                    zones.push_back({ZoneType::EXTRA_MONSTER, playerIdx, e});
                }
            }
            for (int i = 0; i < 5; ++i) {
                if (isMMZEmpty(playerIdx, i) && isMMZPointedToByLink(playerIdx, i)) {
                    zones.push_back({ZoneType::MAIN_MONSTER, playerIdx, i});
                }
            }
        } else {
            // Fusion, Synchro, Xyz in MR5
            for (int e = 0; e < 2; ++e) {
                if (canPlayerUseEMZ(playerIdx, e)) {
                    zones.push_back({ZoneType::EXTRA_MONSTER, playerIdx, e});
                }
            }
            for (int i = 0; i < 5; ++i) {
                if (isMMZEmpty(playerIdx, i)) {
                    zones.push_back({ZoneType::MAIN_MONSTER, playerIdx, i});
                }
            }
        }
    }

    return zones;
}

bool Field::placeMonster(int playerIdx, ZoneLocation loc, std::shared_ptr<MonsterCard> card,
                         BattlePosition pos, int currentTurn,
                         const std::vector<std::shared_ptr<Card>>& materials) {
    if (!card) return false;

    if (loc.type == ZoneType::MAIN_MONSTER) {
        if (!isMMZEmpty(playerIdx, loc.index)) return false;
        mainMonsterZones[playerIdx][loc.index].place(card, pos, currentTurn, materials);
        card->setController(playerIdx);
        card->setLocation(CardLocation(LocationType::MAIN_MONSTER_ZONE, playerIdx, loc.index));
        return true;
    } else if (loc.type == ZoneType::EXTRA_MONSTER) {
        if (!canPlayerUseEMZ(playerIdx, loc.index)) return false;
        extraMonsterZones[loc.index].place(card, pos, currentTurn, materials);
        emzControllers[loc.index] = playerIdx;
        card->setController(playerIdx);
        card->setLocation(CardLocation(LocationType::EXTRA_MONSTER_ZONE, playerIdx, loc.index));
        return true;
    }
    return false;
}

std::shared_ptr<MonsterCard> Field::removeMonster(ZoneLocation loc) {
    if (loc.type == ZoneType::MAIN_MONSTER) {
        if (loc.playerIndex >= 0 && loc.playerIndex < 2 && loc.index >= 0 && loc.index < 5) {
            return mainMonsterZones[loc.playerIndex][loc.index].clear();
        }
    } else if (loc.type == ZoneType::EXTRA_MONSTER) {
        if (loc.index >= 0 && loc.index < 2) {
            auto card = extraMonsterZones[loc.index].clear();
            emzControllers[loc.index] = -1;
            return card;
        }
    }
    return nullptr;
}

MonsterSlot* Field::getMonsterSlot(ZoneLocation loc) {
    if (loc.type == ZoneType::MAIN_MONSTER) {
        return getMMZSlot(loc.playerIndex, loc.index);
    } else if (loc.type == ZoneType::EXTRA_MONSTER) {
        return getEMZSlot(loc.index);
    }
    return nullptr;
}

const MonsterSlot* Field::getMonsterSlot(ZoneLocation loc) const {
    if (loc.type == ZoneType::MAIN_MONSTER) {
        return getMMZSlot(loc.playerIndex, loc.index);
    } else if (loc.type == ZoneType::EXTRA_MONSTER) {
        return getEMZSlot(loc.index);
    }
    return nullptr;
}

MonsterSlot* Field::getMMZSlot(int playerIdx, int zoneIdx) {
    if (playerIdx < 0 || playerIdx > 1 || zoneIdx < 0 || zoneIdx > 4) return nullptr;
    return &mainMonsterZones[playerIdx][zoneIdx];
}

const MonsterSlot* Field::getMMZSlot(int playerIdx, int zoneIdx) const {
    if (playerIdx < 0 || playerIdx > 1 || zoneIdx < 0 || zoneIdx > 4) return nullptr;
    return &mainMonsterZones[playerIdx][zoneIdx];
}

MonsterSlot* Field::getEMZSlot(int emzIdx) {
    if (emzIdx < 0 || emzIdx > 1) return nullptr;
    return &extraMonsterZones[emzIdx];
}

const MonsterSlot* Field::getEMZSlot(int emzIdx) const {
    if (emzIdx < 0 || emzIdx > 1) return nullptr;
    return &extraMonsterZones[emzIdx];
}

bool Field::placeSpellTrap(int playerIdx, int zoneIdx, std::shared_ptr<Card> card, bool isSet) {
    if (playerIdx < 0 || playerIdx > 1 || zoneIdx < 0 || zoneIdx > 4) return false;
    if (!spellTrapZones[playerIdx][zoneIdx].isEmpty()) return false;
    spellTrapZones[playerIdx][zoneIdx].place(card, isSet, false);
    if (card) {
        card->setController(playerIdx);
        card->setLocation(CardLocation(LocationType::SPELL_TRAP_ZONE, playerIdx, zoneIdx));
    }
    return true;
}

bool Field::placePendulum(int playerIdx, int zoneIdx, std::shared_ptr<Card> card) {
    if (playerIdx < 0 || playerIdx > 1) return false;
    if (zoneIdx != 0 && zoneIdx != 4) return false; // Left or Right Pendulum zone
    if (!spellTrapZones[playerIdx][zoneIdx].isEmpty()) return false;
    spellTrapZones[playerIdx][zoneIdx].place(card, false, true);
    return true;
}

std::shared_ptr<Card> Field::removeSpellTrap(int playerIdx, int zoneIdx) {
    if (playerIdx < 0 || playerIdx > 1 || zoneIdx < 0 || zoneIdx > 4) return nullptr;
    return spellTrapZones[playerIdx][zoneIdx].clear();
}

SpellTrapSlot* Field::getSTZSlot(int playerIdx, int zoneIdx) {
    if (playerIdx < 0 || playerIdx > 1 || zoneIdx < 0 || zoneIdx > 4) return nullptr;
    return &spellTrapZones[playerIdx][zoneIdx];
}

const SpellTrapSlot* Field::getSTZSlot(int playerIdx, int zoneIdx) const {
    if (playerIdx < 0 || playerIdx > 1 || zoneIdx < 0 || zoneIdx > 4) return nullptr;
    return &spellTrapZones[playerIdx][zoneIdx];
}

bool Field::placeFieldSpell(int playerIdx, std::shared_ptr<Card> card) {
    if (playerIdx < 0 || playerIdx > 1) return false;
    fieldZones[playerIdx] = card;
    if (card) {
        card->setController(playerIdx);
        card->setLocation(CardLocation(LocationType::FIELD_SPELL_ZONE, playerIdx, 0));
    }
    return true;
}

std::shared_ptr<Card> Field::removeFieldSpell(int playerIdx) {
    if (playerIdx < 0 || playerIdx > 1) return nullptr;
    auto old = fieldZones[playerIdx];
    fieldZones[playerIdx] = nullptr;
    return old;
}

std::shared_ptr<Card> Field::getFieldSpell(int playerIdx) const {
    if (playerIdx < 0 || playerIdx > 1) return nullptr;
    return fieldZones[playerIdx];
}

std::shared_ptr<Card> Field::removeCardFromLocation(const CardLocation& loc) {
    if (loc.type == LocationType::MAIN_MONSTER_ZONE) {
        return removeMonster({ZoneType::MAIN_MONSTER, loc.playerIdx, loc.zoneIdx});
    } else if (loc.type == LocationType::EXTRA_MONSTER_ZONE) {
        return removeMonster({ZoneType::EXTRA_MONSTER, loc.playerIdx, loc.zoneIdx});
    } else if (loc.type == LocationType::SPELL_TRAP_ZONE || loc.type == LocationType::PENDULUM_ZONE) {
        return removeSpellTrap(loc.playerIdx, loc.zoneIdx);
    } else if (loc.type == LocationType::FIELD_SPELL_ZONE) {
        return removeFieldSpell(loc.playerIdx);
    }
    return nullptr;
}

bool Field::isLocationEmpty(const CardLocation& loc) const {
    if (loc.type == LocationType::MAIN_MONSTER_ZONE) {
        return isMMZEmpty(loc.playerIdx, loc.zoneIdx);
    } else if (loc.type == LocationType::EXTRA_MONSTER_ZONE) {
        return isEMZEmpty(loc.zoneIdx);
    } else if (loc.type == LocationType::SPELL_TRAP_ZONE || loc.type == LocationType::PENDULUM_ZONE) {
        return isSTZEmpty(loc.playerIdx, loc.zoneIdx);
    } else if (loc.type == LocationType::FIELD_SPELL_ZONE) {
        return isFieldSpellEmpty(loc.playerIdx);
    }
    return false;
}

void Field::resetTurnFlags() {
    for (int p = 0; p < 2; ++p) {
        for (int i = 0; i < 5; ++i) {
            mainMonsterZones[p][i].resetTurnFlags();
        }
    }
    for (int e = 0; e < 2; ++e) {
        extraMonsterZones[e].resetTurnFlags();
    }
}

namespace {
const size_t CELL = 16;   // characters per zone cell (5 cells + gaps fit in a 100 column console)

// Truncates to `w` visible characters (UTF-8 aware) with ".." and pads with spaces.
std::string fit(const std::string& s, size_t w) {
    std::vector<size_t> starts;   // byte offset of every code point
    for (size_t i = 0; i < s.size(); ++i) {
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) starts.push_back(i);
    }
    std::string out;
    if (starts.size() <= w) {
        out = s;
        out.append(w - starts.size(), ' ');
    } else {
        out = s.substr(0, starts[w - 2]) + "..";
    }
    return out;
}

// Two display lines for a monster slot: name, and ATK/DEF (+ extra info)
std::pair<std::string, std::string> monsterCell(const MonsterSlot& slot) {
    if (slot.isEmpty()) return {fit("[ Empty ]", CELL), fit("", CELL)};
    auto c = slot.getCard();
    if (slot.getPosition() == BattlePosition::FACEDOWN_DEFENSE) return {fit("[ SET ]", CELL), fit("DEF (face-down)", CELL)};
    std::string l2;
    if (slot.getPosition() == BattlePosition::FACEUP_ATTACK) l2 = "ATK " + std::to_string(c->getAtk());
    else l2 = "DEF " + std::to_string(c->getDef());
    if (c->getCategory() == MonsterCategory::LINK) l2 += " L" + std::to_string(c->getLinkRating());
    if (c->getCategory() == MonsterCategory::XYZ) l2 += " M" + std::to_string(slot.getOverlayMaterials().size());
    return {fit(c->getName(), CELL), fit(l2, CELL)};
}

std::string spellTrapCell(const SpellTrapSlot& slot, int zoneIdx) {
    if (slot.isEmpty()) {
        if (zoneIdx == 0) return fit("[ P-L: Empty ]", CELL);
        if (zoneIdx == 4) return fit("[ P-R: Empty ]", CELL);
        return fit("[ Empty ]", CELL);
    }
    if (slot.isFaceDown()) return fit("[ SET ]", CELL);
    return fit(slot.getCard()->getName(), CELL);
}
} // namespace

void Field::printField(const std::string& p0Name, const std::string& p1Name, int p0LP, int p1LP) const {
    const std::string pad(6, ' ');
    auto fieldSpell = [&](int p) {
        return fieldZones[p] ? fieldZones[p]->getName() : std::string("-");
    };
    auto emzLines = [&](int e) -> std::pair<std::string, std::string> {
        if (extraMonsterZones[e].isEmpty()) return {fit("[ EMZ " + std::to_string(e) + ": Empty ]", CELL), fit("", CELL)};
        auto cell = monsterCell(extraMonsterZones[e]);
        std::string owner = (emzControllers[e] == 0) ? "(P1) " : "(P2) ";
        return {fit(owner + extraMonsterZones[e].getCard()->getName(), CELL), cell.second};
    };

    std::cout << "============================== DUEL FIELD (MASTER RULE 5) ==============================\n";
    std::cout << " [P2] " << p1Name << " (LP: " << p1LP << ")    Field Spell: " << fieldSpell(1) << "\n";

    // P2 is drawn upside down: zone 4 on the left
    std::cout << "S/T : ";
    for (int i = 4; i >= 0; --i) std::cout << spellTrapCell(spellTrapZones[1][i], i) << " ";
    std::cout << "\n";
    std::string l1 = "MMZ : ", l2 = pad;
    for (int i = 4; i >= 0; --i) {
        auto c = monsterCell(mainMonsterZones[1][i]);
        l1 += c.first + " "; l2 += c.second + " ";
    }
    std::cout << l1 << "\n" << l2 << "\n";

    // Extra Monster Zones sit above columns 1 and 3
    auto e0 = emzLines(0), e1 = emzLines(1);
    const size_t colStep = CELL + 1;
    std::string gap0(colStep, ' ');
    std::string gap1(colStep * 2 - CELL, ' ');
    std::cout << pad << gap0 << e0.first << gap1 << e1.first << "\n";
    std::cout << pad << gap0 << e0.second << gap1 << e1.second << "\n";

    l1 = "MMZ : "; l2 = pad;
    for (int i = 0; i < 5; ++i) {
        auto c = monsterCell(mainMonsterZones[0][i]);
        l1 += c.first + " "; l2 += c.second + " ";
    }
    std::cout << l1 << "\n" << l2 << "\n";
    std::cout << "S/T : ";
    for (int i = 0; i < 5; ++i) std::cout << spellTrapCell(spellTrapZones[0][i], i) << " ";
    std::cout << "\n";
    std::cout << " [P1] " << p0Name << " (LP: " << p0LP << ")    Field Spell: " << fieldSpell(0) << "\n";
    std::cout << "=========================================================================================\n";
}

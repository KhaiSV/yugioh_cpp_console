#pragma once
#include "Card.h"
#include <vector>
#include <memory>
#include <string>

enum class Attribute {
    LIGHT, DARK, WATER, FIRE, EARTH, WIND, DIVINE
};

enum class MonsterCategory {
    NORMAL,
    EFFECT,
    FUSION,
    RITUAL,
    SYNCHRO,
    XYZ,
    LINK,
    PENDULUM
};

enum class BattlePosition {
    FACEUP_ATTACK,
    FACEUP_DEFENSE,
    FACEDOWN_DEFENSE
};

namespace LinkArrow {
    constexpr int TOP_LEFT     = 1 << 0;
    constexpr int TOP          = 1 << 1;
    constexpr int TOP_RIGHT    = 1 << 2;
    constexpr int LEFT         = 1 << 3;
    constexpr int RIGHT        = 1 << 4;
    constexpr int BOTTOM_LEFT  = 1 << 5;
    constexpr int BOTTOM       = 1 << 6;
    constexpr int BOTTOM_RIGHT = 1 << 7;
}

// [Design pattern] Inheritance / Polymorphism - concrete subclass of Card (overrides printInfo).
class MonsterCard : public Card {
private:
    int level;          // Level for Normal/Effect/Fusion/Synchro/Ritual, Rank for Xyz, 0 for Link
    int atk;
    int def;            // -1 for Link monsters (Link monsters cannot have DEF)
    Attribute attribute;
    MonsterCategory category;
    bool isTunerMonster;
    int linkRating;     // 0 if not Link monster
    int linkArrows;     // bitmask of LinkArrow
    int scale;          // Pendulum scale, 0 if not Pendulum
    struct EquipBonus { std::weak_ptr<Card> equip; int atk; int def; };
    std::vector<EquipBonus> equipBonuses;
    bool specialSummonOnly = false;   // Ritual / "cannot be Normal Summoned" monsters

public:
    // General Monster constructor
    MonsterCard(std::string name, std::string description, int levelOrRank, int atk, int def,
                Attribute attribute, MonsterCategory category = MonsterCategory::NORMAL,
                bool isTuner = false, int linkRating = 0, int linkArrows = 0, int scale = 0, int owner = 0);

    // Helpers
    int getLevel() const;
    int getRank() const;
    int getAtk() const;
    int getDef() const;
    Attribute getAttribute() const;
    MonsterCategory getCategory() const;
    bool isTuner() const;
    int getLinkRating() const;
    int getLinkArrows() const;
    int getScale() const;

    bool isExtraDeckMonster() const;
    bool canBeNormalSummoned() const { return !isExtraDeckMonster() && !specialSummonOnly; }
    // ATK/DEF bonus that lasts only while `equip` is still on the field
    void addEquipBonus(const std::shared_ptr<Card>& equip, int atkBonus, int defBonus);
    void setSpecialSummonOnly(bool v) { specialSummonOnly = v; }
    bool hasLinkArrow(int arrow) const;
    std::string getAttributeString() const;
    std::string getCategoryString() const;
    std::string getLinkArrowsString() const;

    void printInfo() const override;
};

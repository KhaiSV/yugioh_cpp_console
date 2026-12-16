#include "MonsterCard.h"
#include <sstream>

MonsterCard::MonsterCard(std::string name, std::string description, int levelOrRank, int atk, int def,
                         Attribute attribute, MonsterCategory category,
                         bool isTuner, int linkRating, int linkArrows, int scale, int owner)
    : Card(name, description, CardType::MONSTER, owner),
      level(levelOrRank),
      atk(atk),
      def(category == MonsterCategory::LINK ? -1 : def),
      attribute(attribute),
      category(category),
      isTunerMonster(isTuner),
      linkRating(linkRating),
      linkArrows(linkArrows),
      scale(scale) {}

int MonsterCard::getLevel() const {
    if (category == MonsterCategory::XYZ || category == MonsterCategory::LINK) return 0;
    return level;
}

int MonsterCard::getRank() const {
    if (category == MonsterCategory::XYZ) return level;
    return 0;
}

int MonsterCard::getAtk() const {
    int total = atk;
    for (const auto& b : equipBonuses) {
        auto e = b.equip.lock();
        if (e && e->getLocation().type == LocationType::SPELL_TRAP_ZONE) total += b.atk;
    }
    return total < 0 ? 0 : total;
}

int MonsterCard::getDef() const {
    if (def < 0) return def;   // Link monsters have no DEF
    int total = def;
    for (const auto& b : equipBonuses) {
        auto e = b.equip.lock();
        if (e && e->getLocation().type == LocationType::SPELL_TRAP_ZONE) total += b.def;
    }
    return total < 0 ? 0 : total;
}

void MonsterCard::addEquipBonus(const std::shared_ptr<Card>& equip, int atkBonus, int defBonus) {
    equipBonuses.push_back({equip, atkBonus, defBonus});
}
Attribute MonsterCard::getAttribute() const { return attribute; }
MonsterCategory MonsterCard::getCategory() const { return category; }
bool MonsterCard::isTuner() const { return isTunerMonster; }
int MonsterCard::getLinkRating() const { return linkRating; }
int MonsterCard::getLinkArrows() const { return linkArrows; }
int MonsterCard::getScale() const { return scale; }

bool MonsterCard::isExtraDeckMonster() const {
    return category == MonsterCategory::FUSION ||
           category == MonsterCategory::SYNCHRO ||
           category == MonsterCategory::XYZ ||
           category == MonsterCategory::LINK;
}

bool MonsterCard::hasLinkArrow(int arrow) const {
    return (linkArrows & arrow) != 0;
}

std::string MonsterCard::getAttributeString() const {
    switch (attribute) {
        case Attribute::LIGHT:  return "LIGHT";
        case Attribute::DARK:   return "DARK";
        case Attribute::WATER:  return "WATER";
        case Attribute::FIRE:   return "FIRE";
        case Attribute::EARTH:  return "EARTH";
        case Attribute::WIND:   return "WIND";
        case Attribute::DIVINE: return "DIVINE";
        default:                return "UNKNOWN";
    }
}

std::string MonsterCard::getCategoryString() const {
    std::string s;
    switch (category) {
        case MonsterCategory::NORMAL:   s = "Normal"; break;
        case MonsterCategory::EFFECT:   s = "Effect"; break;
        case MonsterCategory::FUSION:   s = "Fusion"; break;
        case MonsterCategory::RITUAL:   s = "Ritual"; break;
        case MonsterCategory::SYNCHRO:  s = "Synchro"; break;
        case MonsterCategory::XYZ:      s = "Xyz"; break;
        case MonsterCategory::LINK:     s = "Link"; break;
        case MonsterCategory::PENDULUM: s = "Pendulum"; break;
        default:                        s = "Monster"; break;
    }
    if (isTunerMonster) s += "/Tuner";
    return s;
}

std::string MonsterCard::getLinkArrowsString() const {
    if (category != MonsterCategory::LINK) return "";
    std::string arrows = "[ ";
    if (linkArrows & LinkArrow::TOP_LEFT) arrows += "TL ";
    if (linkArrows & LinkArrow::TOP) arrows += "T ";
    if (linkArrows & LinkArrow::TOP_RIGHT) arrows += "TR ";
    if (linkArrows & LinkArrow::LEFT) arrows += "L ";
    if (linkArrows & LinkArrow::RIGHT) arrows += "R ";
    if (linkArrows & LinkArrow::BOTTOM_LEFT) arrows += "BL ";
    if (linkArrows & LinkArrow::BOTTOM) arrows += "B ";
    if (linkArrows & LinkArrow::BOTTOM_RIGHT) arrows += "BR ";
    arrows += "]";
    return arrows;
}

void MonsterCard::printInfo() const {
    std::cout << "========================================" << std::endl;
    std::cout << name << " [" << getAttributeString() << "] [" << getCategoryString() << "]";
    if (!race.empty()) std::cout << " [" << race << "]";
    if (cardId) std::cout << "  (ID " << cardId << ")";
    std::cout << std::endl;
    if (category == MonsterCategory::XYZ) {
        std::cout << "Rank: " << getRank() << " | ATK: " << atk << " | DEF: " << def << std::endl;
    } else if (category == MonsterCategory::LINK) {
        std::cout << "LINK-" << linkRating << " | ATK: " << atk << " | Arrows: " << getLinkArrowsString() << std::endl;
    } else {
        std::cout << "Level: " << level << " | ATK: " << atk << " | DEF: " << def;
        if (category == MonsterCategory::PENDULUM) {
            std::cout << " | Scale: " << scale;
        }
        std::cout << std::endl;
    }
    std::cout << "Description: " << description << std::endl;
    std::cout << "========================================" << std::endl;
}

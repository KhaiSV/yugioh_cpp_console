#include "CardLocation.h"

std::string CardLocation::toString() const {
    std::string s;
    std::string pStr = "P" + std::to_string(playerIdx + 1) + ": ";
    switch (type) {
        case LocationType::MAIN_DECK:
            return pStr + "Main Deck";
        case LocationType::EXTRA_DECK_FACEDOWN:
            return pStr + "Extra Deck (Face-down)";
        case LocationType::EXTRA_DECK_FACEUP:
            return pStr + "Extra Deck (Face-up)";
        case LocationType::HAND:
            return pStr + "Hand";
        case LocationType::MAIN_MONSTER_ZONE:
            return pStr + "Main Monster Zone " + std::to_string(zoneIdx);
        case LocationType::EXTRA_MONSTER_ZONE:
            return pStr + "Extra Monster Zone " + std::to_string(zoneIdx);
        case LocationType::SPELL_TRAP_ZONE:
            return pStr + "Spell/Trap Zone " + std::to_string(zoneIdx);
        case LocationType::PENDULUM_ZONE:
            return pStr + (zoneIdx == 0 ? "Left Pendulum Zone (STZ 0)" : "Right Pendulum Zone (STZ 4)");
        case LocationType::FIELD_SPELL_ZONE:
            return pStr + "Field Spell Zone";
        case LocationType::XYZ_MATERIAL:
            return pStr + "Xyz Material (Zone " + std::to_string(zoneIdx) + ", Index " + std::to_string(overlayIdx) + ")";
        case LocationType::GRAVEYARD:
            return pStr + "Graveyard (GY)";
        case LocationType::BANISHED_FACEUP:
            return pStr + "Banished (Face-up)";
        case LocationType::BANISHED_FACEDOWN:
            return pStr + "Banished (Face-down)";
        default:
            return "Unknown Location";
    }
}

#pragma once
#include <string>

enum class LocationType {
    MAIN_DECK,
    EXTRA_DECK_FACEDOWN,
    EXTRA_DECK_FACEUP,     // Face-up in Extra Deck (Pendulum monsters sent from field)
    HAND,
    MAIN_MONSTER_ZONE,     // 0..4
    EXTRA_MONSTER_ZONE,    // 0..1
    SPELL_TRAP_ZONE,       // 0..4
    PENDULUM_ZONE,         // STZ 0 (Left) or STZ 4 (Right)
    FIELD_SPELL_ZONE,      // Field spell zone
    XYZ_MATERIAL,          // Attached under an Xyz monster in MMZ/EMZ
    GRAVEYARD,
    BANISHED_FACEUP,
    BANISHED_FACEDOWN
};

enum class DeckPlacement {
    TOP,
    BOTTOM,
    SHUFFLE
};

struct CardLocation {
    LocationType type;
    int playerIdx;   // 0 or 1 (owner or controller depending on context)
    int zoneIdx;     // 0..4 for MMZ/STZ, 0..1 for EMZ, -1 if not applicable
    int overlayIdx;  // Index in overlay materials if XYZ_MATERIAL, else -1

    CardLocation(LocationType t = LocationType::MAIN_DECK, int p = 0, int z = -1, int o = -1)
        : type(t), playerIdx(p), zoneIdx(z), overlayIdx(o) {}

    bool operator==(const CardLocation& other) const {
        return type == other.type && playerIdx == other.playerIdx &&
               zoneIdx == other.zoneIdx && overlayIdx == other.overlayIdx;
    }

    bool isFieldLocation() const {
        return type == LocationType::MAIN_MONSTER_ZONE ||
               type == LocationType::EXTRA_MONSTER_ZONE ||
               type == LocationType::SPELL_TRAP_ZONE ||
               type == LocationType::PENDULUM_ZONE ||
               type == LocationType::FIELD_SPELL_ZONE;
    }

    std::string toString() const;
};

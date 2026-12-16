#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "Card.h"

// One row of data/cards.json (the parts the game uses; the JSON file itself keeps every field).
// [Design pattern] Data Transfer Object / value object - one plain row of data/cards.json, no behaviour.
struct CardData {
    int id = 0;
    std::string name, type, humanType, frameType, desc, race, attribute, archetype;
    int level = 0, atk = 0, def = -1, scale = 0, linkval = 0;
    std::vector<std::string> linkMarkers;
    std::vector<std::string> setCodes;   // e.g. "LOB-EN001 (Ultra Rare)" style entries from card_sets
    std::string banlistOCG;              // "", "Forbidden", "Limited", "Semi-Limited"
    int popularityRank = 0;
    bool hasEffect = false;

    bool isMonster() const { return type.find("Monster") != std::string::npos; }
};

struct DeckList {
    std::string name;
    std::vector<std::shared_ptr<Card>> main;
    std::vector<std::shared_ptr<Card>> extra;
};

// [Design pattern] Repository (loads, indexes and finds CardData) + Factory Method.
// create() builds a brand new MonsterCard / SpellCard / TrapCard from a CardData, so every copy of a card in a deck is its
// own object (a Prototype-like "fresh instance from a template" idea). The caller never uses `new` or picks the subclass.
class CardDatabase {
public:
    // Loads data/cards.json. Returns false and fills `error` on failure.
    bool load(const std::string& path, std::string& error);

    size_t size() const { return cards.size(); }
    const std::vector<CardData>& all() const { return cards; }
    const CardData* find(int id) const;
    const CardData* findByName(const std::string& name) const;   // case-insensitive, exact name

    // Builds a fresh Card instance (every copy in a deck must be its own object)
    std::shared_ptr<Card> create(int id) const;
    static std::shared_ptr<Card> create(const CardData& data);

    // Reads a deck file: {"name": "...", "main": [{"id": 123, "count": 3}, ...], "extra": [...]}
    // Entries may also be plain ids or {"name": "Exact Card Name", "count": n}.
    bool loadDeck(const std::string& path, DeckList& out, std::string& error) const;

    // Finds data/<relative> next to the exe, in the working directory, or one/two folders above either.
    static std::string findDataFile(const std::string& relative);

private:
    std::vector<CardData> cards;
    std::map<int, size_t> byId;
    std::map<std::string, size_t> byName;
};

#include "CardDatabase.h"
#include "Json.h"
#include "MonsterCard.h"
#include "CardScripts.h"
#include "SpellCard.h"
#include "TrapCard.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace {
std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool readFile(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    if (out.size() >= 3 && static_cast<unsigned char>(out[0]) == 0xEF &&
        static_cast<unsigned char>(out[1]) == 0xBB && static_cast<unsigned char>(out[2]) == 0xBF) {
        out.erase(0, 3);   // UTF-8 BOM (Notepad likes to add one)
    }
    return true;
}

Attribute toAttribute(const std::string& a) {
    if (a == "LIGHT") return Attribute::LIGHT;
    if (a == "WATER") return Attribute::WATER;
    if (a == "FIRE") return Attribute::FIRE;
    if (a == "EARTH") return Attribute::EARTH;
    if (a == "WIND") return Attribute::WIND;
    if (a == "DIVINE") return Attribute::DIVINE;
    return Attribute::DARK;
}

int toArrow(const std::string& m) {
    if (m == "Top-Left") return LinkArrow::TOP_LEFT;
    if (m == "Top") return LinkArrow::TOP;
    if (m == "Top-Right") return LinkArrow::TOP_RIGHT;
    if (m == "Left") return LinkArrow::LEFT;
    if (m == "Right") return LinkArrow::RIGHT;
    if (m == "Bottom-Left") return LinkArrow::BOTTOM_LEFT;
    if (m == "Bottom") return LinkArrow::BOTTOM;
    if (m == "Bottom-Right") return LinkArrow::BOTTOM_RIGHT;
    return 0;
}

MonsterCategory toCategory(const std::string& frame) {
    std::string base = frame;
    const std::string pend = "_pendulum";
    bool pendulum = base.size() > pend.size() && base.compare(base.size() - pend.size(), pend.size(), pend) == 0;
    if (pendulum) base.erase(base.size() - pend.size());
    if (base == "fusion") return MonsterCategory::FUSION;
    if (base == "synchro") return MonsterCategory::SYNCHRO;
    if (base == "xyz") return MonsterCategory::XYZ;
    if (base == "link") return MonsterCategory::LINK;
    if (pendulum) return MonsterCategory::PENDULUM;
    if (base == "ritual") return MonsterCategory::RITUAL;
    if (base == "normal") return MonsterCategory::NORMAL;
    return MonsterCategory::EFFECT;
}

SpellType toSpellType(const std::string& r) {
    if (r == "Continuous") return SpellType::CONTINUOUS;
    if (r == "Equip") return SpellType::EQUIP;
    if (r == "Field") return SpellType::FIELD;
    if (r == "Quick-Play") return SpellType::QUICK_PLAY;
    if (r == "Ritual") return SpellType::RITUAL;
    return SpellType::NORMAL;
}

TrapType toTrapType(const std::string& r) {
    if (r == "Continuous") return TrapType::CONTINUOUS;
    if (r == "Counter") return TrapType::COUNTER;
    return TrapType::NORMAL;
}
} // namespace

std::string CardDatabase::findDataFile(const std::string& relative) {
    std::vector<fs::path> bases = {fs::current_path()};
#ifdef _WIN32
    char buf[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH) bases.push_back(fs::path(buf).parent_path());
#endif
    for (const auto& base : bases) {
        fs::path cur = base;
        for (int up = 0; up < 3; ++up) {
            fs::path candidate = cur / "data" / relative;
            std::error_code ec;
            if (fs::exists(candidate, ec)) return candidate.string();
            if (!cur.has_parent_path() || cur.parent_path() == cur) break;
            cur = cur.parent_path();
        }
    }
    return "data/" + relative;   // not found: caller reports this path in its error message
}

bool CardDatabase::load(const std::string& path, std::string& error) {
    std::string text;
    if (!readFile(path, text)) {
        error = "Cannot open card database: " + path + "\n(Generate it with: python tools/import_cards.py)";
        return false;
    }
    Json root;
    try {
        root = Json::parse(text);
    } catch (const std::exception& e) {
        error = path + ": " + e.what();
        return false;
    }
    const Json& list = root["cards"];
    if (!list.isArray()) {
        error = path + ": missing \"cards\" array";
        return false;
    }

    cards.clear(); byId.clear(); byName.clear();
    cards.reserve(list.size());
    for (const Json& j : list.items()) {
        CardData d;
        d.id = j["id"].asInt();
        d.name = j["name"].asString();
        if (d.id == 0 || d.name.empty()) continue;
        d.type = j["type"].asString();
        d.humanType = j["humanReadableCardType"].asString();
        d.frameType = j["frameType"].asString();
        d.desc = j["desc"].asString();
        d.race = j["race"].asString();
        d.attribute = j["attribute"].asString();
        d.archetype = j["archetype"].asString();
        d.level = j["level"].asInt();
        d.atk = j["atk"].asInt();
        d.def = j.has("def") ? j["def"].asInt() : -1;
        d.scale = j["scale"].asInt();
        d.linkval = j["linkval"].asInt();
        for (const Json& m : j["linkmarkers"].items()) d.linkMarkers.push_back(m.asString());
        for (const Json& s : j["card_sets"].items()) {
            d.setCodes.push_back(s["set_code"].asString() + " (" + s["set_rarity"].asString() + ")");
        }
        d.banlistOCG = j["banlist_info"]["ban_ocg"].asString();
        d.popularityRank = j["misc"]["popularity_rank"].asInt();
        d.hasEffect = j["misc"]["has_effect"].asBool();

        byId[d.id] = cards.size();
        byName.emplace(lower(d.name), cards.size());
        cards.push_back(std::move(d));
    }
    if (cards.empty()) {
        error = path + ": no cards found";
        return false;
    }
    return true;
}

const CardData* CardDatabase::find(int id) const {
    auto it = byId.find(id);
    return it == byId.end() ? nullptr : &cards[it->second];
}

const CardData* CardDatabase::findByName(const std::string& name) const {
    auto it = byName.find(lower(name));
    return it == byName.end() ? nullptr : &cards[it->second];
}

std::shared_ptr<Card> CardDatabase::create(int id) const {
    const CardData* d = find(id);
    return d ? create(*d) : nullptr;
}

std::shared_ptr<Card> CardDatabase::create(const CardData& d) {
    std::shared_ptr<Card> card;
    if (d.frameType == "spell") {
        card = std::make_shared<SpellCard>(d.name, d.desc, toSpellType(d.race));
    } else if (d.frameType == "trap") {
        card = std::make_shared<TrapCard>(d.name, d.desc, toTrapType(d.race));
    } else {
        MonsterCategory cat = toCategory(d.frameType);
        bool tuner = d.type.find("Tuner") != std::string::npos;
        int arrows = 0;
        for (const auto& m : d.linkMarkers) arrows |= toArrow(m);
        int levelOrRank = (cat == MonsterCategory::LINK) ? 0 : d.level;
        auto m = std::make_shared<MonsterCard>(d.name, d.desc, levelOrRank, d.atk, d.def, toAttribute(d.attribute),
                                               cat, tuner, d.linkval, arrows, d.scale);
        std::string text = lower(d.desc);
        bool noNormal = cat == MonsterCategory::RITUAL ||
                        text.find("cannot be normal summoned") != std::string::npos ||
                        text.find("cannot be normal set") != std::string::npos;
        m->setSpecialSummonOnly(noNormal);
        card = m;
    }
    card->setCardId(d.id);
    card->setRace(d.race);
    card->setArchetype(d.archetype);
    CardScripts::attach(card);
    return card;
}

bool CardDatabase::loadDeck(const std::string& path, DeckList& out, std::string& error) const {
    std::string text;
    if (!readFile(path, text)) {
        error = "Cannot open deck file: " + path;
        return false;
    }
    Json root;
    try {
        root = Json::parse(text);
    } catch (const std::exception& e) {
        error = path + ": " + e.what();
        return false;
    }

    out = DeckList{};
    out.name = root["name"].asString("Deck");

    auto readSection = [&](const char* key, std::vector<std::shared_ptr<Card>>& dest) -> bool {
        for (const Json& e : root[key].items()) {
            int count = 1;
            const CardData* d = nullptr;
            std::string ref;
            if (e.isNumber()) {
                d = find(e.asInt());
                ref = std::to_string(e.asInt());
            } else {
                count = e.has("count") ? e["count"].asInt() : 1;
                if (e.has("id")) { d = find(e["id"].asInt()); ref = std::to_string(e["id"].asInt()); }
                else { d = findByName(e["name"].asString()); ref = "\"" + e["name"].asString() + "\""; }
            }
            if (!d) { error = path + ": unknown card " + ref + " in \"" + key + "\""; return false; }
            if (count < 1 || count > 3) { error = path + ": " + d->name + " has count " + std::to_string(count) + " (allowed 1-3)"; return false; }
            for (int i = 0; i < count; ++i) dest.push_back(create(*d));
        }
        return true;
    };
    if (!readSection("main", out.main) || !readSection("extra", out.extra)) return false;

    if (out.main.size() < 40 || out.main.size() > 60) {
        error = path + ": Main Deck must have 40-60 cards (has " + std::to_string(out.main.size()) + ")";
        return false;
    }
    if (out.extra.size() > 15) {
        error = path + ": Extra Deck can have at most 15 cards (has " + std::to_string(out.extra.size()) + ")";
        return false;
    }
    // No more than 3 copies of the same card across main + extra
    std::map<int, int> copies;
    for (const auto* v : {&out.main, &out.extra})
        for (const auto& c : *v)
            if (++copies[c->getCardId()] > 3) { error = path + ": more than 3 copies of " + c->getName(); return false; }
    return true;
}

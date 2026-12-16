#!/usr/bin/env python3
"""
Generates data/decks/player1.json and player2.json from data/cards.json.

The main decks are built from cards whose effects ARE implemented (see src/CardScripts.cpp) plus a few
vanilla beaters. The Extra Decks are picked from popular Fusion / Synchro / Xyz / Link monsters that work
with the generic summon rules the engine has (their own effects are not implemented).

Deck file format:  {"name": "...", "main": [{"id": 123, "name": "(optional, for humans)", "count": 2}], "extra": [...]}
Entries may also be {"name": "Exact Card Name", "count": 2} or a bare id. Edit the files to build your own decks.
"""
import json, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
cards = json.load(open(os.path.join(ROOT, "data", "cards.json"), encoding="utf-8"))["cards"]
by_name = {c["name"]: c for c in cards}

DECKS = {
    "player1.json": ("Player 1 - Control Staples", [
        # monsters
        ("Sangan", 2), ("Witch of the Black Forest", 2), ("Mystic Tomato", 1), ("Cyber Dragon", 2),
        ("Effect Veiler", 2), ("Ash Blossom & Joyous Spring", 2), ("Kuriboh", 2), ("Man-Eater Bug", 1),
        ("Gravekeeper's Spy", 1), ("Magician of Faith", 1), ("Dark Magician", 2), ("Summoned Skull", 2),
        ("Gemini Elf", 2), ("Gagaga Magician", 2), ("Jinzo", 1),
        # spells
        ("Pot of Greed", 1), ("Raigeki", 1), ("Dark Hole", 1), ("Monster Reborn", 1), ("Foolish Burial", 1),
        ("Mystical Space Typhoon", 2), ("Book of Moon", 1), ("Heavy Storm", 1), ("Graceful Charity", 1),
        ("Axe of Despair", 1),
        # traps
        ("Mirror Force", 1), ("Solemn Judgment", 1), ("Trap Hole", 1), ("Sakuretsu Armor", 1),
    ], 0),
    "player2.json": ("Player 2 - Hand Traps & Removal", [
        # monsters
        ("Ghost Ogre & Snow Rabbit", 2), ("Ghost Belle & Haunted Mansion", 2), ("D.D. Crow", 2), ("Effect Veiler", 2),
        ("Ash Blossom & Joyous Spring", 2), ("Kuriboh", 1), ("Mystic Tomato", 2), ("Man-Eater Bug", 2),
        ("Gravekeeper's Spy", 2), ("Magician of Faith", 1), ("Blue-Eyes White Dragon", 2), ("Red-Eyes Black Dragon", 2),
        ("Jinzo", 1), ("Cyber Dragon", 1), ("Witch of the Black Forest", 1),
        # spells
        ("Upstart Goblin", 1), ("Raigeki", 1), ("Lightning Vortex", 1), ("Fissure", 1), ("Smashing Ground", 1),
        ("Hammer Shot", 1), ("Twin Twisters", 1), ("Cosmic Cyclone", 1), ("Card Destruction", 1),
        ("Harpie's Feather Duster", 1), ("Monster Reborn", 1),
        # traps
        ("Solemn Strike", 1), ("Magic Cylinder", 1), ("Torrential Tribute", 1), ("Infinite Impermanence", 1),
    ], 1),
}

def lvl(c): return c.get("level", 0)

fusion = [c for c in cards if c["frameType"] == "fusion" and lvl(c) <= 8]
synchro = [c for c in cards if c["frameType"] == "synchro" and 5 <= lvl(c) <= 8]
xyz4 = [c for c in cards if c["frameType"] == "xyz" and lvl(c) == 4]
link = [c for c in cards if c["frameType"] == "link" and c.get("linkval", 0) <= 2]
EXTRA = [(fusion, 4), (synchro, 4), (xyz4, 4), (link, 3)]

def pick(pool, n, seat):
    out = [c for i, c in enumerate(pool) if i % 2 == seat]   # seat 0 / 1 take alternating cards, so the decks differ
    return out[:n]

def entry(c, count): return {"id": c["id"], "name": c["name"], "count": count}

os.makedirs(os.path.join(ROOT, "data", "decks"), exist_ok=True)
for fname, (title, main_list, seat) in DECKS.items():
    main = []
    for name, count in main_list:
        if name not in by_name:
            sys.exit(f"card not in data/cards.json: {name}")
        main.append(entry(by_name[name], count))
    extra = [entry(c, 1) for pool, n in EXTRA for c in pick(pool, n, seat)]
    total = sum(e["count"] for e in main)
    assert 40 <= total <= 60, (fname, total)
    with open(os.path.join(ROOT, "data", "decks", fname), "w", encoding="utf-8", newline="\n") as f:
        json.dump({"name": title, "main": main, "extra": extra}, f, ensure_ascii=False, indent=2)
    print(fname, total, "main /", len(extra), "extra")

#!/usr/bin/env python3
"""
Builds data/cards.json (the card database used by the game) from the public YGOPRODeck API.

    python tools/import_cards.py                 # download + keep the 3000 most viewed OCG cards
    python tools/import_cards.py --count 5000
    python tools/import_cards.py --input all.json   # reuse an already downloaded cardinfo.php?misc=yes dump

Card data (names, stats, text, ...) belongs to its respective owners; this tool only fetches it to a local file.
"""
import argparse, json, os, sys, urllib.request

API = "https://db.ygoprodeck.com/api/v7/cardinfo.php?misc=yes"
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Fields copied 1:1 from the API (everything useful for a game; volatile price data is dropped).
KEEP = ["id", "name", "type", "humanReadableCardType", "frameType", "desc", "race", "attribute",
        "level", "atk", "def", "scale", "linkval", "linkmarkers", "archetype",
        "card_sets", "banlist_info", "card_images", "ygoprodeck_url"]

def load(path):
    if path:
        with open(path, encoding="utf-8") as f:
            return json.load(f)["data"]
    req = urllib.request.Request(API, headers={"User-Agent": "ygo-console-card-importer"})
    with urllib.request.urlopen(req, timeout=300) as r:
        return json.load(r)["data"]

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--count", type=int, default=3000)
    ap.add_argument("--input")
    ap.add_argument("--out", default=os.path.join(ROOT, "data", "cards.json"))
    a = ap.parse_args()

    raw = load(a.input)
    cards = []
    for c in raw:
        mi = (c.get("misc_info") or [{}])[0]
        if "OCG" not in mi.get("formats", []):          # this game plays OCG rules
            continue
        if c.get("frameType") in ("token", "skill"):
            continue
        out = {k: c[k] for k in KEEP if k in c}
        out["misc"] = {
            "views": mi.get("views", 0),
            "formats": mi.get("formats", []),
            "tcg_date": mi.get("tcg_date"),
            "ocg_date": mi.get("ocg_date"),
            "has_effect": bool(mi.get("has_effect", 0)),
        }
        cards.append(out)

    cards.sort(key=lambda c: (-c["misc"]["views"], c["name"]))
    cards = cards[: a.count]
    for rank, c in enumerate(cards, 1):
        c["misc"]["popularity_rank"] = rank

    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    with open(a.out, "w", encoding="utf-8", newline="\n") as f:
        json.dump({"source": "YGOPRODeck API v7", "count": len(cards), "cards": cards}, f,
                  ensure_ascii=False, separators=(",", ":"))
    print(f"wrote {len(cards)} cards -> {a.out} ({os.path.getsize(a.out)/1e6:.1f} MB)")

if __name__ == "__main__":
    sys.exit(main())

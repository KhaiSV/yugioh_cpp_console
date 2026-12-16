#include "CardBrowser.h"
#include "Console.h"
#include "Field.h"
#include "Player.h"
#include "MonsterCard.h"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <sstream>

namespace {

using Console::fit;
using Console::Key;

const int CELL_W = 11;       // text width inside a box
const int STRIDE = CELL_W + 3;
const int GRID_W = 100;     // columns used by the field grid; the info panel starts right after
const int WRAP = 74;        // text width of the info panel

const char* RESET = "\033[0m";
const char* C_EMPTY = "\033[90m";
const char* C_MINE = "\033[96m";
const char* C_OPP = "\033[91m";
const char* C_PILE = "\033[93m";
const char* C_SEL = "\033[1;30;103m";   // black on bright yellow

enum Pile { NO_PILE = 0, GY = 1, EXTRA = 2, BANISHED = 3 };

// [Design pattern] View Model: everything one screen cell needs to be drawn, already prepared from the game model.
struct Cell {
    int x = 0;                      // display column, -1 .. 5
    bool selectable = true;
    std::string l[4];
    std::string color = C_EMPTY;
    std::shared_ptr<Card> card;     // card shown in the info panel (null for empty zones / hidden info)
    bool hidden = false;            // a face-down card of the opponent
    Pile pile = NO_PILE;
    int pileOwner = 0;
    std::string note;               // text for the info panel when there is no card
    std::vector<std::string> extra; // additional facts (position, controller, materials ...)
};

struct Row {
    std::string header;
    std::vector<Cell> cells;
};

size_t visibleWidth(const std::string& s) {
    size_t w = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\033') { while (i < s.size() && !((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= 'a' && s[i] <= 'z'))) ++i; continue; }
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) ++w;
    }
    return w;
}

std::vector<std::string> wrap(const std::string& text, size_t width) {
    std::vector<std::string> out;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream words(line);
        std::string w, cur;
        size_t curLen = 0;
        while (words >> w) {
            size_t wl = Console::fit(w, 100000, false).size();   // byte length is fine for ASCII text
            if (curLen && curLen + 1 + wl > width) { out.push_back(cur); cur.clear(); curLen = 0; }
            if (curLen) { cur += ' '; ++curLen; }
            cur += w; curLen += wl;
        }
        out.push_back(cur);
    }
    return out;
}

std::string levelTag(const MonsterCard& m) {
    switch (m.getCategory()) {
        case MonsterCategory::XYZ:  return "Rk" + std::to_string(m.getRank());
        case MonsterCategory::LINK: return "LK" + std::to_string(m.getLinkRating());
        default:                    return "Lv" + std::to_string(m.getLevel());
    }
}

std::string stats(const MonsterCard& m) {
    if (m.getCategory() == MonsterCategory::LINK) return "ATK " + std::to_string(m.getAtk());
    return std::to_string(m.getAtk()) + "/" + std::to_string(m.getDef());
}

std::string subtypeOf(const Card& c) {
    return c.getRace().empty() ? std::string(c.getType() == CardType::SPELL ? "Spell" : "Trap") : c.getRace();
}

// Splits a card name over two lines (break at a space when possible) so long names stay readable.
void setName(Cell& c, const std::string& name) {
    std::string a = Console::fit(name, CELL_W, false);
    if (a == name) { c.l[0] = name; return; }
    size_t cut = name.rfind(' ', CELL_W);
    std::string first, rest;
    if (cut != std::string::npos && cut > 0) { first = name.substr(0, cut); rest = name.substr(cut + 1); }
    else { first = a; rest = name.substr(a.size()); }
    c.l[0] = first;
    c.l[1] = Console::fit(rest, CELL_W, false);
    if (Console::fit(rest, 100000, false).size() > static_cast<size_t>(CELL_W)) c.l[1] = Console::fit(rest, CELL_W - 1, false) + "~";
}

Cell emptyCell(int x, const std::string& what) {
    Cell c;
    c.x = x;
    c.l[1] = "-";
    c.note = what;
    return c;
}

Cell monsterCell(int x, const MonsterSlot& slot, int viewer, int controller, const std::string& zoneName) {
    if (slot.isEmpty()) return emptyCell(x, "Empty " + zoneName);
    Cell c;
    c.x = x;
    auto m = slot.getCard();
    bool faceDown = slot.getPosition() == BattlePosition::FACEDOWN_DEFENSE;
    bool mine = controller == viewer;
    c.color = mine ? C_MINE : C_OPP;
    c.extra.push_back(std::string("Controlled by Player ") + std::to_string(controller + 1) + ", " + zoneName);
    if (faceDown) {
        setName(c, mine ? m->getName() : "???");
        c.l[2] = "(face-down)";
        c.l[3] = "DEF SET";
        c.extra.push_back("Face-down Defense Position.");
        if (mine) c.card = m; else c.hidden = true;
        return c;
    }
    c.card = m;
    bool atk = slot.getPosition() == BattlePosition::FACEUP_ATTACK;
    setName(c, m->getName());
    c.l[2] = stats(*m);
    c.l[3] = levelTag(*m) + (atk ? " ATK" : " DEF");
    if (!slot.getOverlayMaterials().empty()) {
        c.l[3] += " x" + std::to_string(slot.getOverlayMaterials().size());
        std::string mats = "Xyz materials:";
        for (const auto& o : slot.getOverlayMaterials()) mats += " [" + o->getName() + "]";
        c.extra.push_back(mats);
    }
    c.extra.push_back(std::string("Face-up ") + (atk ? "Attack" : "Defense") + " Position.");
    if (slot.hasAttackedThisTurn()) c.extra.push_back("Has attacked this turn.");
    return c;
}

Cell spellTrapCell(int x, const SpellTrapSlot& slot, int viewer, int controller, int zone) {
    if (slot.isEmpty()) return emptyCell(x, "Empty Spell & Trap Zone");
    Cell c;
    c.x = x;
    auto card = slot.getCard();
    bool mine = controller == viewer;
    c.color = mine ? C_MINE : C_OPP;
    c.extra.push_back("Controlled by Player " + std::to_string(controller + 1) + ", Spell & Trap Zone " + std::to_string(zone + 1));
    if (slot.isFaceDown()) {
        setName(c, mine ? card->getName() : "???");
        c.l[2] = "(face-down)";
        c.l[3] = "SET";
        c.extra.push_back("Set face-down.");
        if (mine) c.card = card; else c.hidden = true;
        return c;
    }
    c.card = card;
    setName(c, card->getName());
    c.l[2] = subtypeOf(*card);
    c.l[3] = "Face-up";
    if (auto eq = card->getEquippedTo()) c.extra.push_back("Equipped to: " + eq->getName());
    return c;
}

Cell fieldSpellCell(int x, const std::shared_ptr<Card>& card, int viewer, int owner) {
    Cell c;
    c.x = x;
    c.l[0] = "Field Spell";
    if (!card) { c.l[1] = "-"; c.note = "Empty Field Zone"; return c; }
    c.l[0].clear();
    c.card = card;
    c.color = owner == viewer ? C_MINE : C_OPP;
    c.l[1] = "Field Spell";
    setName(c, card->getName());
    c.l[2] = "Face-up";
    c.l[3] = "";
    c.extra.push_back("Controlled by Player " + std::to_string(owner + 1) + ", Field Zone");
    return c;
}

Cell pileCell(int x, Pile kind, const Player& p, int owner, int viewer) {
    Cell c;
    c.x = x;
    c.pile = kind;
    c.pileOwner = owner;
    c.color = C_PILE;
    int n = 0;
    std::string label, topName;
    if (kind == GY) {
        n = p.getGraveyardCount(); label = "Graveyard";
        if (n) topName = p.getGraveyard().back()->getName();
    } else if (kind == BANISHED) {
        n = p.getBanishedFaceUpCount() + p.getBanishedFaceDownCount(); label = "Banished";
        if (p.getBanishedFaceUpCount()) topName = p.getBanishedFaceUp().back()->getName();
    } else {
        n = p.getExtraDeckCount() + p.getExtraDeckFaceUpCount(); label = "Extra Deck";
    }
    c.l[0] = label;
    c.l[1] = std::to_string(n) + (n == 1 ? " card" : " cards");
    c.l[2] = topName;
    c.note = std::string("Player ") + std::to_string(owner + 1) + "'s " + label + ": " + std::to_string(n) +
             " card(s)." + (kind == EXTRA && owner != viewer ? " (Hidden)" : " Press Enter to open.");
    if (kind == EXTRA && owner != viewer) { c.pile = NO_PILE; c.l[2] = "hidden"; }
    return c;
}

Cell handCell(int x, const std::shared_ptr<Card>& card) {
    Cell c;
    c.x = x;
    c.card = card;
    c.color = C_MINE;
    setName(c, card->getName());
    if (auto m = std::dynamic_pointer_cast<MonsterCard>(card)) {
        c.l[2] = stats(*m);
        c.l[3] = levelTag(*m) + " " + m->getCategoryString();
    } else {
        c.l[2] = subtypeOf(*card);
        c.l[3] = card->getType() == CardType::SPELL ? "Spell" : "Trap";
    }
    return c;
}

std::vector<Row> buildRows(const Field& f, const Player& p1, const Player& p2, int viewer) {
    const Player* ps[2] = {&p1, &p2};
    int opp = 1 - viewer;
    std::vector<Row> rows;

    // Opponent: drawn rotated 180 degrees (zone 5 on the left), like the main field view.
    {
        Row r;
        r.header = "OPPONENT - " + ps[opp]->getName() + "  (LP " + std::to_string(ps[opp]->getLP()) + ", hand " +
                   std::to_string(ps[opp]->getHandCount()) + ", deck " + std::to_string(ps[opp]->getDeckCount()) + ")";
        r.cells.push_back(fieldSpellCell(-1, f.getFieldSpell(opp), viewer, opp));
        for (int x = 0; x < 5; ++x) r.cells.push_back(spellTrapCell(x, *f.getSTZSlot(opp, 4 - x), viewer, opp, 4 - x));
        r.cells.push_back(pileCell(5, GY, *ps[opp], opp, viewer));
        rows.push_back(r);
        Row m;
        m.cells.push_back(pileCell(-1, EXTRA, *ps[opp], opp, viewer));
        for (int x = 0; x < 5; ++x) m.cells.push_back(monsterCell(x, *f.getMMZSlot(opp, 4 - x), viewer, opp, "Main Monster Zone " + std::to_string(5 - x)));
        m.cells.push_back(pileCell(5, BANISHED, *ps[opp], opp, viewer));
        rows.push_back(m);
    }
    {
        Row e;
        for (int i = 0; i < 2; ++i) {
            int ctl = f.getEMZController(i);
            Cell c = monsterCell(1 + 2 * i, *f.getEMZSlot(i), viewer, ctl < 0 ? viewer : ctl, "Extra Monster Zone " + std::to_string(i + 1));
            e.cells.push_back(c);
        }
        rows.push_back(e);
    }
    {
        Row m;
        m.header = "YOU - " + ps[viewer]->getName() + "  (LP " + std::to_string(ps[viewer]->getLP()) + ", deck " +
                   std::to_string(ps[viewer]->getDeckCount()) + ")";
        m.cells.push_back(pileCell(-1, EXTRA, *ps[viewer], viewer, viewer));
        for (int x = 0; x < 5; ++x) m.cells.push_back(monsterCell(x, *f.getMMZSlot(viewer, x), viewer, viewer, "Main Monster Zone " + std::to_string(x + 1)));
        m.cells.push_back(pileCell(5, BANISHED, *ps[viewer], viewer, viewer));
        rows.push_back(m);
        Row s;
        s.cells.push_back(fieldSpellCell(-1, f.getFieldSpell(viewer), viewer, viewer));
        for (int x = 0; x < 5; ++x) s.cells.push_back(spellTrapCell(x, *f.getSTZSlot(viewer, x), viewer, viewer, x));
        s.cells.push_back(pileCell(5, GY, *ps[viewer], viewer, viewer));
        rows.push_back(s);
    }
    const auto& hand = ps[viewer]->getHand();
    if (hand.empty()) {
        Row h;
        h.header = "HAND (empty)";
        Cell c = emptyCell(2, "Empty hand");
        h.cells.push_back(c);
        rows.push_back(h);
    } else {
        for (size_t i = 0; i < hand.size(); i += 7) {
            Row h;
            if (i == 0) h.header = "HAND (" + std::to_string(hand.size()) + ")";
            for (size_t j = i; j < hand.size() && j < i + 7; ++j) h.cells.push_back(handCell(static_cast<int>(j - i) - 1, hand[j]));
            rows.push_back(h);
        }
    }
    return rows;
}

// ---- info panel ---------------------------------------------------------------------------------------------
std::vector<std::string> infoLines(const Cell& c) {
    std::vector<std::string> out;
    if (c.hidden) {
        out.push_back("\033[1mFace-down card\033[0m");
        out.push_back("This is an opponent's Set card. You cannot see what it is.");
        for (const auto& e : c.extra) out.push_back(e);
        return out;
    }
    if (!c.card) {
        out.push_back("\033[1m" + c.note + "\033[0m");
        for (const auto& e : c.extra) out.push_back(e);
        return out;
    }
    const Card& card = *c.card;
    std::string head = "\033[1m" + card.getName() + "\033[0m";
    if (card.getCardId()) head += "   (ID " + std::to_string(card.getCardId()) + ")";
    out.push_back(head);
    if (auto m = std::dynamic_pointer_cast<MonsterCard>(c.card)) {
        out.push_back("[" + m->getAttributeString() + "] [" + m->getCategoryString() + "] [" + m->getRace() + "]");
        std::string s;
        if (m->getCategory() == MonsterCategory::XYZ) s = "Rank " + std::to_string(m->getRank()) + "   ATK " + std::to_string(m->getAtk()) + " / DEF " + std::to_string(m->getDef());
        else if (m->getCategory() == MonsterCategory::LINK) s = "LINK-" + std::to_string(m->getLinkRating()) + "   ATK " + std::to_string(m->getAtk()) + "   Arrows: " + m->getLinkArrowsString();
        else {
            s = "Level " + std::to_string(m->getLevel()) + "   ATK " + std::to_string(m->getAtk()) + " / DEF " + std::to_string(m->getDef());
            if (m->getCategory() == MonsterCategory::PENDULUM) s += "   Scale " + std::to_string(m->getScale());
        }
        out.push_back(s);
    } else {
        out.push_back(std::string(card.getType() == CardType::SPELL ? "Spell Card" : "Trap Card") + "  [" + subtypeOf(card) + "]");
    }
    if (!card.getArchetype().empty()) out.push_back("Archetype: " + card.getArchetype());
    for (const auto& e : c.extra) out.push_back(e);
    if (card.isEffectNegated()) out.push_back("\033[91mEffects are negated until the end of the turn.\033[0m");
    out.push_back("");
    for (auto& w : wrap(card.getDescription(), WRAP)) out.push_back(w);
    out.push_back("");
    bool hasText = card.getType() != CardType::MONSTER;
    if (auto m = std::dynamic_pointer_cast<MonsterCard>(c.card)) hasText = m->getCategory() != MonsterCategory::NORMAL;
    if (card.isScripted()) out.push_back("\033[92m>> Effects implemented in this game.\033[0m");
    else if (hasText) out.push_back("\033[90m>> Effects NOT implemented: plays as a card with stats only.\033[0m");
    return out;
}

// ---- drawing ------------------------------------------------------------------------------------------------
void boxLines(const Cell& c, bool selected, std::string out[6]) {
    std::string border = "+" + std::string(CELL_W, '-') + "+";
    std::string pre = selected ? C_SEL : c.color;
    out[0] = pre + border + RESET;
    for (int i = 0; i < 4; ++i) out[1 + i] = pre + "|" + fit(c.l[i], CELL_W) + "|" + RESET;
    out[5] = pre + border + RESET;
}

std::string drawRow(const Row& r, int selCol, bool isSelRow, std::vector<std::string>& lines) {
    if (!r.header.empty()) lines.push_back(std::string("\033[1m") + " " + r.header + RESET);
    std::string out[6];
    std::vector<std::string> buf(6);
    int pos = 0;   // visible columns written so far
    for (size_t i = 0; i < r.cells.size(); ++i) {
        const Cell& c = r.cells[i];
        int want = 1 + (c.x + 1) * STRIDE;
        std::string pad(static_cast<size_t>(std::max(0, want - pos)), ' ');
        boxLines(c, isSelRow && static_cast<int>(i) == selCol, out);
        for (int k = 0; k < 6; ++k) buf[k] += pad + out[k];
        pos = want + CELL_W + 2;
    }
    for (auto& b : buf) lines.push_back(b);
    return "";
}


// ---- horizontal card strip (Graveyard / Banished / Extra Deck): rows of cards like the hand ------------------
void openPile(const Cell& c, const Player& owner, int viewer) {
    std::string who = "Player " + std::to_string(c.pileOwner + 1) + " ";
    if (c.pile == GY) CardBrowser::browseStrip(who + "Graveyard", owner.getGraveyard());
    else if (c.pile == BANISHED) CardBrowser::browseStrip(who + "Banished (face-up)", owner.getBanishedFaceUp());
    else if (c.pile == EXTRA && c.pileOwner == viewer) {
        std::vector<std::shared_ptr<Card>> all = owner.getExtraDeck();
        for (const auto& x : owner.getExtraDeckFaceUp()) all.push_back(x);
        CardBrowser::browseStrip(who + "Extra Deck", all);
    }
}

} // namespace

namespace {

void normalize(const std::vector<Row>& rows, CardBrowser::Cursor& cur) {
    if (cur.row < 0 || cur.row >= static_cast<int>(rows.size())) {
        // first use: start on the first hand card (or the last row)
        cur.row = static_cast<int>(rows.size()) - 1;
        for (size_t r = 0; r < rows.size(); ++r)
            if (rows[r].header.rfind("HAND", 0) == 0) { cur.row = static_cast<int>(r); break; }
        cur.col = 0;
        cur.wantX = rows[cur.row].cells[0].x;
    }
    int n = static_cast<int>(rows[cur.row].cells.size());
    if (cur.col >= n) cur.col = n - 1;
}

} // namespace

namespace {
// grid/strip on the left, info panel (fixed height) and optional event log on the right
std::vector<std::string> withPanel(std::vector<std::string> lines, const std::vector<std::string>& info,
                                   const std::vector<std::string>* log, int infoHeight, int logHeight) {
    std::vector<std::string> right;
    for (int i = 0; i < infoHeight; ++i) {
        if (i < static_cast<int>(info.size())) right.push_back(i == infoHeight - 1 && static_cast<int>(info.size()) > infoHeight ? "..." : info[i]);
        else right.push_back("");
    }
    if (log) {
        right.push_back("\033[90m--- Event log " + std::string(WRAP - 12, '-') + "\033[0m");
        std::vector<std::string> wrapped;
        for (const auto& m : *log) for (const auto& w : wrap(m, WRAP)) wrapped.push_back(w);
        size_t from = wrapped.size() > static_cast<size_t>(logHeight) ? wrapped.size() - logHeight : 0;
        int n = 0;
        for (size_t i = from; i < wrapped.size(); ++i, ++n) right.push_back(wrapped[i]);
        for (; n < logHeight; ++n) right.push_back("");
    }
    size_t height = std::max(lines.size(), right.size());
    lines.resize(height);
    for (size_t i = 0; i < height; ++i) {
        std::string& l = lines[i];
        size_t w = visibleWidth(l);
        if (w < static_cast<size_t>(GRID_W)) l.append(GRID_W - w, ' ');
        l += std::string("\033[90m|\033[0m ") + (i < right.size() ? right[i] : std::string());
    }
    return lines;
}
}

std::vector<std::string> CardBrowser::screen(const Field& field, const Player& p1, const Player& p2, int viewer,
                                             Cursor& cursor, bool showCursor, const std::vector<std::string>* log,
                                             int infoHeight, int logHeight) {
    std::vector<Row> rows = buildRows(field, p1, p2, viewer);
    normalize(rows, cursor);
    std::vector<std::string> lines;
    for (size_t r = 0; r < rows.size(); ++r)
        drawRow(rows[r], showCursor ? cursor.col : -1, showCursor && static_cast<int>(r) == cursor.row, lines);

    // info panel to the right of the grid
    std::vector<std::string> info;
    if (showCursor) {
        const Cell& cur = rows[cursor.row].cells[cursor.col];
        // empty zones show nothing at all
        bool empty = !cur.card && !cur.hidden && cur.pile == NO_PILE && cur.note.rfind("Empty", 0) == 0;
        if (!empty) info = infoLines(cur);
    } else {
        info.push_back("\033[90mCard info is shown here while you move the cursor.\033[0m");
    }
    return withPanel(std::move(lines), info, log, infoHeight, logHeight);
}

bool CardBrowser::handleKey(const Field& field, const Player& p1, const Player& p2, int viewer, Cursor& cursor,
                            const Console::KeyPress& key, bool openPiles) {
    Console::KeyPress k = key;
    if (k.key == Key::Char) {   // W/A/S/D move the cursor, E opens the pile under it
        switch (k.ch) {
            case 'w': case 'W': k.key = Key::Up; break;
            case 's': case 'S': k.key = Key::Down; break;
            case 'a': case 'A': k.key = Key::Left; break;
            case 'd': case 'D': k.key = Key::Right; break;
            case 'e': case 'E': k.key = Key::Enter; break;
            default: break;
        }
    }
    std::vector<Row> rows = buildRows(field, p1, p2, viewer);
    normalize(rows, cursor);
    const Player* ps[2] = {&p1, &p2};
    const Cell& cur = rows[cursor.row].cells[cursor.col];
    if (k.key == Key::Enter) {
        if (cur.pile == NO_PILE || !openPiles) return false;
        openPile(cur, *ps[cur.pileOwner], viewer);
        return true;
    }
    if (k.key == Key::Left || k.key == Key::Right) {
        int dir = k.key == Key::Left ? -1 : 1;
        int c = cursor.col + dir;
        if (c >= 0 && c < static_cast<int>(rows[cursor.row].cells.size())) {
            cursor.col = c;
            cursor.wantX = rows[cursor.row].cells[c].x;
        }
        return true;
    }
    if (k.key == Key::Up || k.key == Key::Down) {
        int dir = k.key == Key::Up ? -1 : 1;
        int r = cursor.row + dir;
        if (r >= 0 && r < static_cast<int>(rows.size())) {
            int best = 0, bestD = 1000;
            for (size_t c = 0; c < rows[r].cells.size(); ++c) {
                int d = std::abs(rows[r].cells[c].x - cursor.wantX);
                if (d < bestD) { bestD = d; best = static_cast<int>(c); }
            }
            cursor.row = r;
            cursor.col = best;
        }
        return true;
    }
    return false;
}

void CardBrowser::run(const Field& field, const Player& p1, const Player& p2, int viewer, int turn, const std::string& phase) {
    Cursor cursor;
    Console::hideCursor(true);
    for (;;) {
        std::vector<std::string> lines;
        lines.push_back("\033[1m CARD BROWSER   Turn " + std::to_string(turn) + " | " + phase + " | viewing as " +
                        (viewer == 0 ? p1.getName() : p2.getName()) + "\033[0m");
        lines.push_back(" W/A/S/D or arrows: move cursor    E / Enter: open pile    Esc: back to the game");
        auto body = screen(field, p1, p2, viewer, cursor, true);
        lines.insert(lines.end(), body.begin(), body.end());
        Console::present(lines);
        auto k = Console::readKey();
        if (k.key == Key::Eof) { Console::hideCursor(false); std::exit(0); }
        if (k.key == Key::Esc || k.key == Key::Backspace || (k.key == Key::Char && (k.ch == 'q' || k.ch == 'Q'))) break;
        handleKey(field, p1, p2, viewer, cursor, k);
    }
    Console::hideCursor(false);
}

CardBrowser::Picked CardBrowser::pick(const Field& field, const Player& p1, const Player& p2, int viewer, Cursor& cursor) {
    std::vector<Row> rows = buildRows(field, p1, p2, viewer);
    normalize(rows, cursor);
    const Cell& c = rows[cursor.row].cells[cursor.col];
    return {c.card, static_cast<int>(c.pile), c.pileOwner, c.hidden};
}

std::vector<std::string> CardBrowser::strip(const std::string& title, const std::vector<std::shared_ptr<Card>>& cards, int sel,
                                            const std::vector<std::string>* log, int infoHeight, int logHeight) {
    std::vector<Row> rows;
    for (size_t i = 0; i < cards.size(); i += 7) {
        Row r;
        if (i == 0) r.header = title + " (" + std::to_string(cards.size()) + " cards)";
        for (size_t j = i; j < cards.size() && j < i + 7; ++j) r.cells.push_back(handCell(static_cast<int>(j - i) - 1, cards[j]));
        rows.push_back(r);
    }
    if (rows.empty()) {
        Row r;
        r.header = title + " (empty)";
        rows.push_back(r);
    }
    std::vector<std::string> lines;
    for (size_t r = 0; r < rows.size(); ++r)
        drawRow(rows[r], sel % 7, static_cast<int>(r) == sel / 7, lines);
    std::vector<std::string> info;
    if (!cards.empty() && sel >= 0 && sel < static_cast<int>(cards.size())) {
        Cell c;
        c.card = cards[sel];
        info = infoLines(c);
    }
    return withPanel(std::move(lines), info, log, infoHeight, logHeight);
}

void CardBrowser::browseStrip(const std::string& title, const std::vector<std::shared_ptr<Card>>& cards) {
    int sel = 0;
    const int n = static_cast<int>(cards.size());
    Console::hideCursor(true);
    for (;;) {
        std::vector<std::string> lines;
        lines.push_back("\033[1m " + title + "\033[0m      A/D/W/S or arrows: move    Esc / Enter: back");
        auto body = strip(title, cards, sel, nullptr, 20, 0);
        lines.insert(lines.end(), body.begin(), body.end());
        Console::present(lines);
        auto k = Console::readKey();
        if (k.key == Key::Eof) { Console::hideCursor(false); std::exit(0); }
        if (k.key == Key::Esc || k.key == Key::Enter || k.key == Key::Backspace) break;
        Key key = k.key;
        if (key == Key::Char) {
            switch (k.ch) {
                case 'a': case 'A': key = Key::Left; break;
                case 'd': case 'D': key = Key::Right; break;
                case 'w': case 'W': key = Key::Up; break;
                case 's': case 'S': key = Key::Down; break;
                case 'e': case 'E': case 'q': case 'Q': key = Key::Enter; break;
                default: break;
            }
            if (key == Key::Enter) break;
        }
        if (key == Key::Left && sel > 0) --sel;
        else if (key == Key::Right && sel + 1 < n) ++sel;
        else if (key == Key::Up && sel - 7 >= 0) sel -= 7;
        else if (key == Key::Down && sel + 7 < n) sel += 7;
        else if (key == Key::Down && sel / 7 < (n - 1) / 7) sel = n - 1;
    }
    Console::hideCursor(false);
}

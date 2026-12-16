#pragma once
#include <string>
#include <vector>
#include <memory>
#include "Console.h"
#include "Card.h"

class Field;
class Player;

// Cursor over the duel field (Master-Duel style): arrow keys lightly hop from card to card, the info panel shows the
// card under the cursor. Visible cards and the viewer's own Set cards show their text; the opponent's Set cards and
// empty zones show nothing. Needs Console::interactive().
// [Design pattern] View / Presenter (MVC style). The Model is Field + Player; CardBrowser turns it into view-models (Row /
// Cell in CardBrowser.cpp) and then into text lines. It never changes the game state - GameManager (the controller) does.
namespace CardBrowser {
    struct Cursor { int row = -1; int col = 0; int wantX = 0; };

    // The field grid, the viewer's hand, an info panel on the right of the grid and (optionally) the event log under
    // the info panel, one string per screen line.
    // showCursor=false draws the grid without highlight (used while a typed prompt is on screen).
    std::vector<std::string> screen(const Field& field, const Player& p1, const Player& p2, int viewer,
                                    Cursor& cursor, bool showCursor, const std::vector<std::string>* log = nullptr,
                                    int infoHeight = 20, int logHeight = 13);

    // Arrow keys or W/A/S/D move the cursor, Enter or E opens the pile under it (read-only) when openPiles is set.
    // Returns true when the key was used.
    bool handleKey(const Field& field, const Player& p1, const Player& p2, int viewer, Cursor& cursor,
                   const Console::KeyPress& key, bool openPiles = true);

    // What is under the cursor. pile: 0 none, 1 Graveyard, 2 Extra Deck, 3 Banished (owner in pileOwner).
    struct Picked { std::shared_ptr<Card> card; int pile = 0; int pileOwner = 0; bool hidden = false; };
    Picked pick(const Field& field, const Player& p1, const Player& p2, int viewer, Cursor& cursor);

    // Cards laid out in rows of 7 like the hand (for Graveyard / Banished / Extra Deck), the selected one highlighted,
    // with the info panel (and the log) on the right.
    std::vector<std::string> strip(const std::string& title, const std::vector<std::shared_ptr<Card>>& cards, int selected,
                                   const std::vector<std::string>* log = nullptr, int infoHeight = 20, int logHeight = 13);
    // Read-only viewer for such a list: A/D/W/S or arrows move, Esc leaves.
    void browseStrip(const std::string& title, const std::vector<std::shared_ptr<Card>>& cards);

    // Stand-alone full screen browsing until Esc (used by Tab during prompts).
    void run(const Field& field, const Player& p1, const Player& p2, int viewer, int turn, const std::string& phase);
}

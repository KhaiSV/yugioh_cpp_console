#pragma once
#include "Player.h"
#include "Field.h"
#include "SummonEngine.h"
#include "BattleEngine.h"
#include "ChainManager.h"
#include "GameIO.h"
#include "Effect.h"
#include "CardBrowser.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <deque>

#include "Phase.h"
#include "CardBrowser.h"

// [Design pattern] Mediator: GameManager is the only class that knows Player, Field, ChainManager and the rule engines and
// coordinates them; those classes do not talk to each other directly.
// [Design pattern] Adapter / Dependency Inversion: it implements GameIO for the console, so scripts can ask "choose",
// "confirm" and "log" without knowing about the UI.
// [Design pattern] State machine: runTurn() walks the Phase states (see Phase.h).
// Also the Controller of the MVC split (CardBrowser = view, Field/Player = model).
class GameManager : public GameIO {
private:
    Player player1;
    Player player2;
    Field field;
    ChainManager chain;

    int currentPlayerIdx; // 0 or 1
    Phase currentPhase;
    int turnCount;
    bool running;
    // [Design pattern] Observer / event queue: events raised while a chain resolves are queued here and dispatched afterwards
    // (flushEvents -> processEvent), so effects react to them in the right order.
    std::vector<GameEvent> pendingEvents;   // events raised while a chain resolves
    bool draining = false;
    std::deque<std::string> eventLog;   // shown under the field after every redraw

public:
    GameManager(std::string p1Name, std::string p2Name);

    // Loads data/cards.json + data/decks/player{1,2}.json, shuffles and draws the opening hands.
    bool setupGame();

    // GameIO: what card scripts use to talk to the players
    void log(const std::string& message) override;
    int choose(int playerIdx, const std::string& prompt, const std::vector<std::string>& options, bool optional) override;
    bool confirm(int playerIdx, const std::string& prompt) override;
    void queueEvent(const GameEvent& ev) override;
    void declareLoss(int playerIdx, const std::string& reason) override;
    void startGameLoop();

private:
    Player& getCurrentPlayer();
    Player& getOpponentPlayer();
    int getOpponentPlayerIdx() const;

    // Screen handling: every action ends with a full clear + redraw. Results go to the event log so they stay visible.
    void redraw();
    void addLog(const std::string& line);
    void notify(const std::string& line);   // addLog + print immediately
    void pauseForEnter();
    static const char* phaseName(Phase p);

    void runTurn();
    bool handleMainPhase(bool isMainPhase2);   // true = the player chose to go to the Battle Phase
    void discardToHandLimit();
    void handleBattlePhase();

    // Summoning actions
    void promptNormalSummon();
    void promptExtraDeckSummon();
    void promptChangePosition();
    void viewHandAndFieldCards();
    // Arrow-key UI helpers (used only when Console::interactive())
    // Prompts: the field + card info stay on screen (W/A/S/D moves the cursor), Up/Down + Enter picks.
    // pickFrom returns the index, or -1 when cancelled (cancelLabel empty = not cancellable).
    int pickFrom(int viewer, const std::string& title, const std::vector<std::string>& labels,
                 const std::string& cancelLabel = "", int start = 0);
    // Multi choice: Space toggles, Enter confirms. Returns false when cancelled (Esc).
    bool pickMany(int viewer, const std::string& title, const std::vector<std::string>& labels,
                  size_t minSel, size_t maxSel, std::vector<int>& out);
    int menuCursor = 0;   // highlighted row of the main menu
    CardBrowser::Cursor cursor;   // card cursor on the field (arrow keys)
    int viewerOverride = -1;      // whose cards are visible during a prompt for the other player
    std::vector<std::string> screenLines(int viewer, bool showCursor);
    
    // Effect actions
    void promptActivateEffect();
    struct Option {
        std::shared_ptr<Card> card;
        std::shared_ptr<Effect> effect;
        std::string where;
    };
    // ---- card-centred interface (interactive console): WASD picks a card, its possible actions are listed
    // [Design pattern] Command: an Action is a menu entry that carries the operation to run (a lambda). buildActions() creates a
    // list of them for the card under the cursor and the UI simply executes the chosen one - the UI never needs to know what
    // each action does (summon, set, attack, activate...).
    struct Action { std::string label; std::function<void()> run; };
    enum class PhaseExit { Battle, Main2, End, Quit };
    std::vector<Action> buildActions(const std::shared_ptr<Card>& c, Phase ph);
    PhaseExit interactivePhase(Phase ph);
    void pileLoop(const std::string& title, const std::vector<std::shared_ptr<Card>>& cards, Phase ph);
    void doNormalSummon(std::shared_ptr<MonsterCard> card, bool setIt);
    void doSetSpellTrap(std::shared_ptr<Card> card);
    void doChangePosition(ZoneLocation loc, BattlePosition newPos);
    void doAttack(ZoneLocation attackerLoc);
    void doActivate(const struct Option& o);
    void doExtraDeckSummon(std::shared_ptr<MonsterCard> monster);
    EffectContext makeCtx(int playerIdx, GameEvent* ev);
    std::vector<std::shared_ptr<Card>> candidateCards(int playerIdx, std::vector<int>& zoneMasks) const;
    std::vector<Option> collectActivatable(int playerIdx, GameEvent* ev, bool responseWindow);
    bool activateEffect(int playerIdx, const Option& opt, GameEvent* ev, bool ignoreSpeed = false);
    void runChainBuilding(int firstPriority, GameEvent* ev);   // priority passing; resolves the chain when both pass
    void processEvent(GameEvent& ev);                          // response windows + triggers for one event
    void handleEvent(GameEvent& ev);
    int buildTriggerChain(GameEvent& ev);                      // returns the last activator, or -1 if nothing was activated
    void flushEvents();
    void checkGameEnd();
    void cleanupFieldState();
    void endOfTurnCleanup();
    void promptSetSpellTrap();
    void performAttack(ZoneLocation attackerLoc, bool direct, ZoneLocation targetLoc);

    void executeFusionSummonPrompt(std::shared_ptr<MonsterCard> fusionMonster);
    void executeSynchroSummonPrompt(std::shared_ptr<MonsterCard> synchroMonster);
    void executeXyzSummonPrompt(std::shared_ptr<MonsterCard> xyzMonster);
    void executeLinkSummonPrompt(std::shared_ptr<MonsterCard> linkMonster);

    std::vector<ZoneLocation> getControlledMonstersOnField(int playerIdx) const;
    ZoneLocation promptZoneChoice(const std::vector<ZoneLocation>& availableZones);

    // Safe console input (line based). On end-of-input the game stops instead of spinning forever.
    bool readInt(int& out);
    std::vector<int> readIntList();
};

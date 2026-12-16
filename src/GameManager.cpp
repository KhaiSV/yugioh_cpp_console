#include "GameManager.h"
#include "MonsterCard.h"
#include "SummonEngine.h"
#include "Console.h"
#include "CardBrowser.h"
#include "CardDatabase.h"
#include "CardMovementManager.h"
#include "SpellCard.h"
#include "TrapCard.h"
#include "MonsterCard.h"
#include <iostream>
#include <algorithm>
#include <cstdlib>
#include <sstream>
#include <string>

GameManager::GameManager(std::string p1Name, std::string p2Name)
    : player1(p1Name, 0), player2(p2Name, 1),
      currentPlayerIdx(0), currentPhase(Phase::DRAW_PHASE), turnCount(1), running(true) {
    chain.setLogger([this](const std::string& m) { addLog(m); });
    // A Normal/Quick-Play Spell or Normal/Counter Trap goes to the Graveyard once its link is done (or negated).
    chain.setLinkDoneHook([this](const ChainLink& link, bool negated) {
        const std::shared_ptr<Card>& src = link.source;
        if (!src || src->getType() == CardType::MONSTER) return;
        LocationType lt = src->getLocation().type;
        if (lt != LocationType::SPELL_TRAP_ZONE && lt != LocationType::FIELD_SPELL_ZONE) return;
        bool ongoing = false;
        if (auto sp = std::dynamic_pointer_cast<SpellCard>(src)) {
            ongoing = sp->getSpellType() == SpellType::CONTINUOUS || sp->getSpellType() == SpellType::EQUIP ||
                      sp->getSpellType() == SpellType::FIELD;
        } else if (auto tr = std::dynamic_pointer_cast<TrapCard>(src)) {
            ongoing = tr->getTrapType() == TrapType::CONTINUOUS;
        }
        bool equipWithoutTarget = std::dynamic_pointer_cast<SpellCard>(src) &&
            std::dynamic_pointer_cast<SpellCard>(src)->getSpellType() == SpellType::EQUIP && !src->getEquippedTo();
        if (negated || !ongoing || equipWithoutTarget) {
            std::array<Player*, 2> players = {&player1, &player2};
            CardMovementManager::sendToGraveyard(players, field, src);
        }
    });
}

Player& GameManager::getCurrentPlayer() {
    return (currentPlayerIdx == 0) ? player1 : player2;
}

Player& GameManager::getOpponentPlayer() {
    return (currentPlayerIdx == 0) ? player2 : player1;
}

int GameManager::getOpponentPlayerIdx() const {
    return 1 - currentPlayerIdx;
}

namespace {
bool Ops_onFieldImpl(const std::shared_ptr<Card>& c) { return c && c->getLocation().isFieldLocation(); }
}
#define Ops_onField(c) Ops_onFieldImpl(c)

const char* GameManager::phaseName(Phase p) {
    switch (p) {
        case Phase::DRAW_PHASE:    return "DRAW PHASE";
        case Phase::STANDBY_PHASE: return "STANDBY PHASE";
        case Phase::MAIN_PHASE_1:  return "MAIN PHASE 1";
        case Phase::BATTLE_PHASE:  return "BATTLE PHASE";
        case Phase::MAIN_PHASE_2:  return "MAIN PHASE 2";
        case Phase::END_PHASE:     return "END PHASE";
    }
    return "";
}

void GameManager::addLog(const std::string& line) {
    eventLog.push_back(line);
    while (eventLog.size() > 200) eventLog.pop_front();
}

void GameManager::notify(const std::string& line) {
    addLog(line);
    std::cout << line << "\n";
}

void GameManager::pauseForEnter() {
    std::cout << "\nPress Enter to continue...";
    std::string dummy;
    if (!std::getline(std::cin, dummy)) running = false;
}

// Everything above the prompt as one list of lines: header, field grid, hand, info panel, status and event log.
std::vector<std::string> GameManager::screenLines(int viewer, bool showCursor) {
    std::vector<std::string> lines;
    Player& cur = getCurrentPlayer();
    lines.push_back("=== YU-GI-OH! OCG - MASTER RULE 5 ===   TURN " + std::to_string(turnCount) + " | " + cur.getName() +
                    " | " + phaseName(currentPhase));
    std::vector<std::string> log(eventLog.begin(), eventLog.end());
    auto body = CardBrowser::screen(field, player1, player2, viewer, cursor, showCursor, &log);
    lines.insert(lines.end(), body.begin(), body.end());
    lines.push_back(" Hand: P1 " + std::to_string(player1.getHandCount()) + " | P2 " + std::to_string(player2.getHandCount()) +
                    "   Deck: P1 " + std::to_string(player1.getDeckCount()) + " | P2 " + std::to_string(player2.getDeckCount()) +
                    "   GY: P1 " + std::to_string(player1.getGraveyardCount()) + " | P2 " + std::to_string(player2.getGraveyardCount()));
    lines.push_back(std::string(178, '-'));
    return lines;
}

// Clears the console and redraws header, field and the latest events. Fixed height => layout never jumps.
void GameManager::redraw() {
    if (Console::interactive()) {
        // grid without cursor: a typed prompt follows, the arrow keys are not active here
        int viewer = viewerOverride >= 0 ? viewerOverride : currentPlayerIdx;
        Console::present(screenLines(viewer, false));
        return;
    }
    const int LOG_LINES = 8;
    Console::clear();
    Player& cur = getCurrentPlayer();
    std::cout << "=== YU-GI-OH! OCG - MASTER RULE 5 ===   TURN " << turnCount << " | " << cur.getName()
              << " | " << phaseName(currentPhase) << "\n";
    field.printField(player1.getName(), player2.getName(), player1.getLP(), player2.getLP());
    std::cout << " Hand: P1 " << player1.getHandCount() << " | P2 " << player2.getHandCount()
              << "   Deck: P1 " << player1.getDeckCount() << " | P2 " << player2.getDeckCount()
              << "   GY: P1 " << player1.getGraveyardCount() << " | P2 " << player2.getGraveyardCount() << "\n";
    std::cout << "--- Event log " << std::string(75, '-') << "\n";
    size_t start = eventLog.size() > static_cast<size_t>(LOG_LINES) ? eventLog.size() - LOG_LINES : 0;
    int printed = 0;
    for (size_t i = start; i < eventLog.size(); ++i, ++printed) std::cout << " " << eventLog[i] << "\n";
    for (; printed < LOG_LINES; ++printed) std::cout << "\n";
    std::cout << std::string(90, '-') << "\n";
}

void GameManager::log(const std::string& message) { addLog(message); }

namespace {
// [Design pattern] RAII / scope guard: remembers the old value, sets the new one, and restores it automatically when the
// scope ends (even on early return).
struct ViewerScope {
    int& slot; int old;
    ViewerScope(int& sl, int v) : slot(sl), old(sl) { slot = v; }
    ~ViewerScope() { slot = old; }
};

std::string menuLine(bool selected, const std::string& label) {
    return std::string(selected ? "\033[1;30;103m > " : "   ") + Console::fit(label, 170, true) + "\033[0m";
}
}

int GameManager::pickFrom(int viewer, const std::string& title, const std::vector<std::string>& labelsIn,
                          const std::string& cancelLabel, int start) {
    const bool cancelable = !cancelLabel.empty();
    std::vector<std::string> labels = labelsIn;
    if (cancelable) labels.push_back(cancelLabel);
    const int n = static_cast<int>(labels.size());
    if (n == 0) return -1;
    ViewerScope viewerScope(viewerOverride, viewer);

    if (!Console::interactive()) {
        while (running) {
            redraw();
            std::cout << title << "\n";
            for (size_t i = 0; i < labelsIn.size(); ++i) std::cout << "  " << i << ": " << labelsIn[i] << "\n";
            if (cancelable) std::cout << "  -1: " << cancelLabel << "\n";
            std::cout << "Choice: ";
            int c;
            if (!readInt(c)) continue;
            if (c >= 0 && c < static_cast<int>(labelsIn.size())) return c;
            if (cancelable && c == -1) return -1;
            addLog("Invalid choice.");
        }
        return cancelable ? -1 : 0;
    }

    int hl = std::max(0, std::min(start, n - 1));
    int result = -1;
    Console::hideCursor(true);
    for (;;) {
        std::vector<std::string> lines = screenLines(viewer, true);
        lines.push_back("\033[1m" + title + "\033[0m");
        lines.push_back(std::string("Up/Down + Enter: choose") + (cancelable ? "   Esc: " + cancelLabel : "") +
                        "     W/A/S/D: look at the cards   E: open Graveyard/Extra Deck");
        for (int i = 0; i < n; ++i) lines.push_back(menuLine(i == hl, labels[i]));
        Console::present(lines);
        auto k = Console::readKey();
        if (k.key == Console::Key::Eof) { running = false; result = cancelable ? -1 : 0; break; }
        if (k.key == Console::Key::Up) hl = (hl + n - 1) % n;
        else if (k.key == Console::Key::Down) hl = (hl + 1) % n;
        else if (k.key == Console::Key::Home) hl = 0;
        else if (k.key == Console::Key::End) hl = n - 1;
        else if (k.key == Console::Key::Enter) { result = (cancelable && hl == n - 1) ? -1 : hl; break; }
        else if (k.key == Console::Key::Esc && cancelable) { result = -1; break; }
        else if (k.key == Console::Key::Char) CardBrowser::handleKey(field, player1, player2, viewer, cursor, k);
    }
    Console::hideCursor(false);
    return result;
}

bool GameManager::pickMany(int viewer, const std::string& title, const std::vector<std::string>& labels,
                           size_t minSel, size_t maxSel, std::vector<int>& out) {
    out.clear();
    const int n = static_cast<int>(labels.size());
    ViewerScope viewerScope(viewerOverride, viewer);
    if (!Console::interactive()) {
        redraw();
        std::cout << title << "\n";
        for (int i = 0; i < n; ++i) std::cout << "  " << i << ": " << labels[i] << "\n";
        std::cout << "Enter indices separated by spaces (e.g. 0 2), then press Enter (blank = none): ";
        for (int idx : readIntList()) if (idx < n) out.push_back(idx);
        return true;
    }
    std::vector<bool> on(n, false);
    int hl = 0;
    std::string msg;
    Console::hideCursor(true);
    bool ok = false;
    for (;;) {
        size_t count = std::count(on.begin(), on.end(), true);
        std::vector<std::string> lines = screenLines(viewer, true);
        lines.push_back("\033[1m" + title + "\033[0m");
        std::string need = minSel == maxSel ? std::to_string(minSel) : std::to_string(minSel) + "-" + std::to_string(maxSel);
        lines.push_back("Up/Down: move   Space: select / unselect   Enter: confirm   Esc: cancel   (selected " +
                        std::to_string(count) + ", need " + need + ")   W/A/S/D: look at the cards");
        lines.push_back(msg.empty() ? std::string() : "\033[91m" + msg + "\033[0m");
        for (int i = 0; i < n; ++i) lines.push_back(menuLine(i == hl, std::string(on[i] ? "[x] " : "[ ] ") + labels[i]));
        Console::present(lines);
        msg.clear();
        auto k = Console::readKey();
        if (k.key == Console::Key::Eof) { running = false; break; }
        if (k.key == Console::Key::Up) hl = (hl + n - 1) % n;
        else if (k.key == Console::Key::Down) hl = (hl + 1) % n;
        else if (k.key == Console::Key::Esc) break;
        else if (k.key == Console::Key::Enter) {
            if (count < minSel) msg = "Select at least " + std::to_string(minSel) + ".";
            else { ok = true; break; }
        } else if (k.key == Console::Key::Char && k.ch == ' ') {
            if (!on[hl] && count >= maxSel) msg = "You can select at most " + std::to_string(maxSel) + ".";
            else on[hl] = !on[hl];
        } else if (k.key == Console::Key::Char) {
            CardBrowser::handleKey(field, player1, player2, viewer, cursor, k);
        }
    }
    Console::hideCursor(false);
    if (ok) for (int i = 0; i < n; ++i) if (on[i]) out.push_back(i);
    return ok;
}

int GameManager::choose(int playerIdx, const std::string& prompt, const std::vector<std::string>& options, bool optional) {
    Player& who = (playerIdx == 0) ? player1 : player2;
    return pickFrom(playerIdx, "[" + who.getName() + "] " + prompt, options, optional ? "Cancel" : "", 0);
}

bool GameManager::confirm(int playerIdx, const std::string& prompt) {
    Player& who = (playerIdx == 0) ? player1 : player2;
    return pickFrom(playerIdx, "[" + who.getName() + "] " + prompt, {"Yes", "No"}, "", 0) == 0;
}

void GameManager::queueEvent(const GameEvent& ev) { pendingEvents.push_back(ev); }

void GameManager::declareLoss(int playerIdx, const std::string& reason) {
    if (!running) return;
    Player& loser = (playerIdx == 0) ? player1 : player2;
    Player& winner = (playerIdx == 0) ? player2 : player1;
    addLog(reason + ". " + loser.getName() + " loses! " + winner.getName() + " WINS!");
    running = false;
}

void GameManager::checkGameEnd() {
    if (!running) return;
    bool d1 = player1.getLP() <= 0, d2 = player2.getLP() <= 0;
    if (d1 && d2) { addLog("Both players' LP reached 0: the duel is a DRAW!"); running = false; }
    else if (d1) { addLog(player1.getName() + "'s LP reached 0! " + player2.getName() + " WINS!"); running = false; }
    else if (d2) { addLog(player2.getName() + "'s LP reached 0! " + player1.getName() + " WINS!"); running = false; }
}

// Equip Spells whose monster left the field are destroyed
void GameManager::cleanupFieldState() {
    std::array<Player*, 2> players = {&player1, &player2};
    for (int p = 0; p < 2; ++p) {
        for (int i = 0; i < 5; ++i) {
            const SpellTrapSlot* s = field.getSTZSlot(p, i);
            if (!s || s->isEmpty()) continue;
            auto card = s->getCard();
            auto target = card->getEquippedTo();
            if (target && !target->getLocation().isFieldLocation()) {
                addLog(card->getName() + " is destroyed because its equipped monster left the field.");
                CardMovementManager::sendToGraveyard(players, field, card);
            }
        }
    }
}

void GameManager::endOfTurnCleanup() {
    for (int p = 0; p < 2; ++p) {
        for (int i = 0; i < 5; ++i) {
            if (auto* m = field.getMMZSlot(p, i)) if (!m->isEmpty()) m->getCard()->setEffectsNegated(false);
        }
    }
    for (int e = 0; e < 2; ++e) {
        if (auto* m = field.getEMZSlot(e)) if (!m->isEmpty()) m->getCard()->setEffectsNegated(false);
    }
}

EffectContext GameManager::makeCtx(int playerIdx, GameEvent* ev) {
    std::array<Player*, 2> players = {&player1, &player2};
    return EffectContext{players, field, playerIdx, &chain, this, turnCount, currentPlayerIdx,
                         static_cast<int>(currentPhase), ev, nullptr, {}, -1};
}

// All cards of a player that may hold usable effects, with the zone each one is in
std::vector<std::shared_ptr<Card>> GameManager::candidateCards(int p, std::vector<int>& zoneMasks) const {
    std::vector<std::shared_ptr<Card>> cards;
    const Player& pl = (p == 0) ? player1 : player2;
    auto push = [&](const std::shared_ptr<Card>& c, int mask) { cards.push_back(c); zoneMasks.push_back(mask); };
    for (const auto& c : pl.getHand()) push(c, Z_HAND);
    for (int i = 0; i < 5; ++i) {
        const MonsterSlot* s = field.getMMZSlot(p, i);
        if (s && !s->isEmpty() && s->getPosition() != BattlePosition::FACEDOWN_DEFENSE) push(s->getCard(), Z_MONSTER);
    }
    for (int e = 0; e < 2; ++e) {
        if (field.getEMZController(e) != p) continue;
        const MonsterSlot* s = field.getEMZSlot(e);
        if (s && !s->isEmpty() && s->getPosition() != BattlePosition::FACEDOWN_DEFENSE) push(s->getCard(), Z_MONSTER);
    }
    for (int i = 0; i < 5; ++i) {
        const SpellTrapSlot* s = field.getSTZSlot(p, i);
        if (s && !s->isEmpty()) push(s->getCard(), Z_SPELLTRAP);
    }
    if (auto f = field.getFieldSpell(p)) push(f, Z_SPELLTRAP);
    for (const auto& c : pl.getGraveyard()) push(c, Z_GRAVE);
    return cards;
}

static int freeSTZCount(const Field& f, int p) {
    int n = 0;
    for (int i = 0; i < 5; ++i) if (f.isSTZEmpty(p, i)) ++n;
    return n;
}

static bool isOneShotSpellTrap(const std::shared_ptr<Card>& c) {
    if (auto s = std::dynamic_pointer_cast<SpellCard>(c)) {
        return s->getSpellType() == SpellType::NORMAL || s->getSpellType() == SpellType::QUICK_PLAY || s->getSpellType() == SpellType::RITUAL;
    }
    if (auto t = std::dynamic_pointer_cast<TrapCard>(c)) {
        return t->getTrapType() == TrapType::NORMAL || t->getTrapType() == TrapType::COUNTER;
    }
    return false;
}

// Effects a player may activate right now.
//  responseWindow / non-empty chain: only Quick Effects, Traps and Counter Traps (Spell Speed 2+) that fit the chain.
//  open game state: the turn player's Main Phase, any effect of Spell Speed 1 or 2.
std::vector<GameManager::Option> GameManager::collectActivatable(int p, GameEvent* ev, bool responseWindow) {
    std::vector<Option> out;
    bool open = chain.isEmpty() && !responseWindow;
    if (open && (p != currentPlayerIdx || (currentPhase != Phase::MAIN_PHASE_1 && currentPhase != Phase::MAIN_PHASE_2))) return out;

    bool trapsNegated = false;
    for (int q = 0; q < 2 && !trapsNegated; ++q) {
        for (int i = 0; i < 5; ++i) {
            const MonsterSlot* s = field.getMMZSlot(q, i);
            if (s && !s->isEmpty() && s->getPosition() != BattlePosition::FACEDOWN_DEFENSE &&
                s->getCard()->doesNegateTraps() && !s->getCard()->isEffectNegated()) { trapsNegated = true; break; }
        }
    }

    EffectContext base = makeCtx(p, ev);
    std::vector<int> masks;
    auto cards = candidateCards(p, masks);
    for (size_t k = 0; k < cards.size(); ++k) {
        const auto& card = cards[k];
        int mask = masks[k];
        bool isMonsterCard = card->getType() == CardType::MONSTER;
        CardLocation loc = card->getLocation();
        bool inStz = (loc.type == LocationType::SPELL_TRAP_ZONE || loc.type == LocationType::FIELD_SPELL_ZONE);
        bool setFaceDown = false;
        if (loc.type == LocationType::SPELL_TRAP_ZONE) {
            const SpellTrapSlot* s = field.getSTZSlot(loc.playerIdx, loc.zoneIdx);
            setFaceDown = s && s->isFaceDown();
        }
        if (isMonsterCard && card->isEffectNegated() && (mask & Z_MONSTER)) continue;
        if (card->getType() == CardType::TRAP && trapsNegated) continue;
        // face-up Normal/Quick-Play spells and Normal/Counter traps only stay on the field while resolving
        if (inStz && !setFaceDown && isOneShotSpellTrap(card)) continue;

        for (const auto& eff : card->getEffects()) {
            EffectType t = eff->getType();
            if (t == EffectType::TRIGGER || t == EffectType::CONTINUOUS || t == EffectType::CONDITION) continue;
            if (!(eff->getZones() & mask)) continue;
            if (!chain.canAddLink(eff)) continue;
            if (!open && eff->getSpellSpeed() < 2) continue;

            if (!isMonsterCard && card->getType() != CardType::MONSTER) {
                if (mask == Z_HAND) {
                    if (card->getType() == CardType::TRAP) continue;                    // Traps can't be activated from the hand
                    bool field_spell = std::dynamic_pointer_cast<SpellCard>(card) &&
                        std::dynamic_pointer_cast<SpellCard>(card)->getSpellType() == SpellType::FIELD;
                    if (!field_spell && freeSTZCount(field, p) == 0) continue;                  // needs a free Spell/Trap Zone
                    if (eff->getSpellSpeed() >= 2 && p != currentPlayerIdx) continue;   // Quick-Play only on your own turn
                }
                // A Trap / Quick-Play Spell that was Set this turn can't be activated yet
                bool quick = eff->getSpellSpeed() >= 2;
                if (setFaceDown && quick && card->getTurnPlaced() == turnCount) continue;
            }

            EffectContext ctx = base;
            ctx.source = card;
            if (!eff->checkCondition(ctx)) continue;

            std::string where = (mask == Z_HAND) ? "Hand" : (mask == Z_GRAVE) ? "GY" : (mask == Z_MONSTER) ? "Field" :
                                 (setFaceDown ? "Set" : "S/T");
            out.push_back({card, eff, where});
        }
    }
    return out;
}

// Pays costs / picks targets and puts the effect on the chain. False = the player backed out (nothing changes).
bool GameManager::activateEffect(int p, const Option& opt, GameEvent* ev, bool ignoreSpeed) {
    std::array<Player*, 2> players = {&player1, &player2};
    const auto& card = opt.card;
    CardLocation oldLoc = card->getLocation();
    bool movedFromHand = false, flippedUp = false;

    if (card->getType() != CardType::MONSTER && oldLoc.type == LocationType::HAND) {
        auto sp = std::dynamic_pointer_cast<SpellCard>(card);
        CardLocation dest;
        if (sp && sp->getSpellType() == SpellType::FIELD) {
            dest = CardLocation(LocationType::FIELD_SPELL_ZONE, p, 0);
        } else {
            std::vector<int> freeZones;
            for (int i = 0; i < 5; ++i) if (field.isSTZEmpty(p, i)) freeZones.push_back(i);
            if (freeZones.empty()) return false;
            int zone = freeZones[0];
            if (freeZones.size() > 1) {   // the card is placed face-up on the field first: let the player pick where
                std::vector<std::string> opts;
                for (int z : freeZones) opts.push_back("Spell & Trap Zone " + std::to_string(z + 1));
                int zi = choose(p, "Place \"" + card->getName() + "\" in which zone to activate it? (1 = leftmost on your side)", opts, true);
                if (zi < 0) return false;
                zone = freeZones[zi];
            }
            dest = CardLocation(LocationType::SPELL_TRAP_ZONE, p, zone);
        }
        auto r = CardMovementManager::moveCard(players, field, card, dest, DeckPlacement::SHUFFLE,
                                               BattlePosition::FACEUP_ATTACK, /*isSet=*/false, turnCount);
        if (!r.success) return false;
        card->setTurnPlaced(turnCount);
        movedFromHand = true;
    } else if (oldLoc.type == LocationType::SPELL_TRAP_ZONE) {
        SpellTrapSlot* s = field.getSTZSlot(oldLoc.playerIdx, oldLoc.zoneIdx);
        if (s && s->isFaceDown()) { s->setFaceDown(false); flippedUp = true; }
    }

    EffectContext ctx = makeCtx(p, ev);
    ctx.source = card;
    if (!opt.effect->activate(ctx)) {
        if (movedFromHand) CardMovementManager::returnToHand(players, field, card);
        else if (flippedUp) { if (auto* s = field.getSTZSlot(oldLoc.playerIdx, oldLoc.zoneIdx)) s->setFaceDown(true); }
        return false;
    }
    chain.addLink(opt.effect, p, ctx.targets, card, ev, ignoreSpeed);
    return true;
}

// Priority passing. With an empty chain this is a response window: if both players pass, nothing happens.
void GameManager::runChainBuilding(int firstPriority, GameEvent* ev) {
    int priority = firstPriority;
    int passes = 0;
    while (passes < 2 && running) {
        auto options = collectActivatable(priority, ev, true);
        if (options.empty()) { ++passes; priority = 1 - priority; continue; }   // nothing to respond with: auto-pass

        Player& who = (priority == 0) ? player1 : player2;
        std::vector<std::string> labels;
        for (const auto& o : options) labels.push_back("[" + o.where + "] " + o.card->getName() + " -> " + o.effect->getDescription());
        std::string title = "[" + who.getName() + "] You may respond" +
            (chain.isEmpty() ? std::string(" to this event.") : " (chain length " + std::to_string(chain.getStackSize()) + ").");
        int c = pickFrom(priority, title, labels, "Pass");
        if (!running) break;
        if (c < 0 || c >= static_cast<int>(options.size())) { ++passes; priority = 1 - priority; continue; }

        if (activateEffect(priority, options[c], ev)) {
            passes = 0;
            priority = 1 - priority;    // the opponent of the activator may respond first
        } else {
            addLog("Activation cancelled.");
        }
    }
    if (!chain.isEmpty() && running) {
        if (Console::interactive()) {   // show the activated card on the field (and the chain) for a moment before it resolves
            redraw();
            Console::sleepMs(900);
        }
        chain.resolveChain(makeCtx(currentPlayerIdx, nullptr));
        cleanupFieldState();
        checkGameEnd();
    }
    flushEvents();
}

// Optional trigger effects for the event: turn player first, then the opponent. Returns the last activator or -1.
int GameManager::buildTriggerChain(GameEvent& ev) {
    int last = -1;
    for (int p : {currentPlayerIdx, 1 - currentPlayerIdx}) {
        EffectContext base = makeCtx(p, &ev);
        std::vector<int> masks;
        auto cards = candidateCards(p, masks);
        for (size_t k = 0; k < cards.size() && running; ++k) {
            const auto& card = cards[k];
            if (card->getType() == CardType::MONSTER && card->isEffectNegated() && (masks[k] & Z_MONSTER)) continue;
            for (const auto& eff : card->getEffects()) {
                if (eff->getType() != EffectType::TRIGGER || eff->getTriggerEvent() != ev.type) continue;
                if (!(eff->getZones() & masks[k])) continue;
                EffectContext ctx = base;
                ctx.source = card;
                if (!eff->checkCondition(ctx)) continue;
                if (!confirm(p, "Activate " + card->getName() + " - " + eff->getDescription() + "?")) continue;
                Option opt{card, eff, "Trigger"};
                if (activateEffect(p, opt, &ev, /*ignoreSpeed=*/true)) last = p;
            }
        }
    }
    return last;
}

void GameManager::handleEvent(GameEvent& ev) {
    if (!running) return;
    bool summon = isSummonEvent(ev.type);

    // 1. Response window (Quick Effects / Traps / Counter Traps): summons and attack declarations
    if (summon || ev.type == EventType::ATTACK_DECLARED) {
        runChainBuilding(currentPlayerIdx, &ev);
        if (!running) return;
    }
    // A negated or destroyed summon triggers nothing
    if (summon && (ev.negated || !Ops_onField(ev.card))) return;
    if (ev.negated) return;

    // 2. Trigger effects
    int last = buildTriggerChain(ev);
    if (last >= 0) runChainBuilding(1 - last, &ev);

    // A Flip Summon also flips the monster face-up (Flip effects)
    if (ev.type == EventType::FLIP_SUMMON && Ops_onField(ev.card) && running) {
        GameEvent flipped;
        flipped.type = EventType::FLIPPED;
        flipped.playerIdx = ev.playerIdx;
        flipped.card = ev.card;
        pendingEvents.push_back(flipped);
    }
}

void GameManager::flushEvents() {
    if (draining) return;
    draining = true;
    int guard = 0;
    while (!pendingEvents.empty() && running && guard++ < 200) {
        GameEvent e = pendingEvents.front();
        pendingEvents.erase(pendingEvents.begin());
        handleEvent(e);
        cleanupFieldState();
        checkGameEnd();
    }
    pendingEvents.clear();
    draining = false;
}

void GameManager::processEvent(GameEvent& ev) {
    bool wasDraining = draining;
    handleEvent(ev);
    cleanupFieldState();
    checkGameEnd();
    if (!wasDraining) flushEvents();
}

bool GameManager::readInt(int& out) {
    std::string line;
    if (!std::getline(std::cin, line)) {
        std::cout << "\n[Input closed] Ending the game.\n";
        running = false;
        return false;
    }
    const char* begin = line.c_str();
    char* end = nullptr;
    long v = std::strtol(begin, &end, 10);
    if (end == begin) return false;            // no digits at all
    while (*end == ' ' || *end == '\t' || *end == '\r') ++end;
    if (*end != '\0') return false;            // trailing garbage such as "3abc"
    if (v < -1000000L || v > 1000000L) return false;
    out = static_cast<int>(v);
    return true;
}

// Reads one line of space separated non-negative numbers (duplicates dropped, order kept).
std::vector<int> GameManager::readIntList() {
    std::vector<int> values;
    std::string line;
    if (!std::getline(std::cin, line)) {
        std::cout << "\n[Input closed] Ending the game.\n";
        running = false;
        return values;
    }
    std::istringstream iss(line);
    std::string tok;
    while (iss >> tok) {
        char* end = nullptr;
        long v = std::strtol(tok.c_str(), &end, 10);
        if (*end != '\0' || v < 0 || v > 1000000L) continue;   // ignores -1 and junk
        if (std::find(values.begin(), values.end(), static_cast<int>(v)) == values.end()) {
            values.push_back(static_cast<int>(v));
        }
    }
    return values;
}

bool GameManager::setupGame() {
    CardDatabase db;
    std::string error;
    std::string cardsPath = CardDatabase::findDataFile("cards.json");
    if (!db.load(cardsPath, error)) {
        std::cout << "[ERROR] " << error << "\n";
        return false;
    }

    struct Seat { Player* player; const char* file; };
    for (const Seat& seat : {Seat{&player1, "decks/player1.json"}, Seat{&player2, "decks/player2.json"}}) {
        DeckList deck;
        if (!db.loadDeck(CardDatabase::findDataFile(seat.file), deck, error)) {
            std::cout << "[ERROR] " << error << "\n";
            return false;
        }
        for (const auto& c : deck.main) seat.player->addCardToDeck(c, DeckPlacement::BOTTOM);
        for (const auto& c : deck.extra) seat.player->addCardToExtraDeck(c);
        std::cout << seat.player->getName() << ": \"" << deck.name << "\" (" << deck.main.size()
                  << " main / " << deck.extra.size() << " extra)\n";
    }

    player1.shuffleDeck();
    player2.shuffleDeck();

    // Opening hands: 5 cards
    player1.draw(5);
    player2.draw(5);
    return true;
}

void GameManager::startGameLoop() {
    addLog("Duel start! Each player has 8000 LP and 5 cards in hand.");

    while (running) {
        runTurn();
    }

    redraw();
    std::cout << "\n=======================  GAME OVER  =======================\n";
    std::cout << player1.getName() << " LP: " << player1.getLP() << "  |  "
              << player2.getName() << " LP: " << player2.getLP() << "\n";
}

void GameManager::runTurn() {
    Player& current = getCurrentPlayer();
    current.resetNormalSummons(1);
    field.resetTurnFlags();

    eventLog.clear();
    addLog("TURN " + std::to_string(turnCount) + " - " + current.getName() + "'s turn.");

    // 1. Draw Phase
    currentPhase = Phase::DRAW_PHASE;
    if (turnCount > 1) { // turnCount is a global counter: only the very first turn of the duel skips the draw
        if (!current.draw(1)) {
            addLog(current.getName() + " cannot draw and loses the duel! " + getOpponentPlayer().getName() + " WINS!");
            running = false;
            return;
        }
        addLog(current.getName() + " drew " + current.getHand().back()->getName()
               + ". Hand count: " + std::to_string(current.getHand().size()));
    } else {
        addLog(current.getName() + " skips the draw on Turn 1 (Master Rule 5).");
    }

    // 2. Standby Phase
    currentPhase = Phase::STANDBY_PHASE;

    // 3. Main Phase 1
    currentPhase = Phase::MAIN_PHASE_1;
    if (Console::interactive()) {
        // Card-centred interface: P opens the phase menu. Main Phase 1 -> (Battle Phase -> Main Phase 2) -> End Phase
        PhaseExit ex = interactivePhase(Phase::MAIN_PHASE_1);
        if (!running) return;
        if (ex == PhaseExit::Battle) {
            ex = interactivePhase(Phase::BATTLE_PHASE);
            if (!running) return;
            if (ex == PhaseExit::Main2) {
                interactivePhase(Phase::MAIN_PHASE_2);
                if (!running) return;
            }
        }
    } else {
        bool battle = handleMainPhase(false);

        if (!running) return;

        // 4. Battle Phase (optional: Main Phase 1 can go straight to the End Phase; not allowed on the first turn)
        if (battle) {
            currentPhase = Phase::BATTLE_PHASE;
            handleBattlePhase();
            if (!running) return;

            // 5. Main Phase 2
            currentPhase = Phase::MAIN_PHASE_2;
            handleMainPhase(true);
            if (!running) return;
        } else if (turnCount == 1) {
            addLog("Battle Phase is skipped on Turn 1 (Master Rule 5).");
        }
    }

    // 6. End Phase
    currentPhase = Phase::END_PHASE;
    discardToHandLimit();
    if (!running) return;
    endOfTurnCleanup();

    // Switch turns. turnCount counts every turn of the duel (P1 = 1, P2 = 2, P1 = 3 ...).
    currentPlayerIdx = 1 - currentPlayerIdx;
    turnCount++;
}

// Master Rule 5: at the End Phase a player with more than 6 cards in hand must discard down to 6.
void GameManager::discardToHandLimit() {
    Player& current = getCurrentPlayer();
    while (running && current.getHand().size() > 6) {
        const auto& hand = current.getHand();
        std::vector<std::string> labels;
        for (const auto& c : hand) labels.push_back(c->getName());
        int choice = pickFrom(currentPlayerIdx, "You have " + std::to_string(hand.size()) +
                              " cards in hand (limit 6). Choose a card to discard:", labels, "");
        if (!running) break;
        if (choice < 0 || choice >= static_cast<int>(hand.size())) continue;
        auto card = hand[choice];
        current.removeCardFromHand(card);
        current.sendToGraveyard(card);
        addLog(current.getName() + " discarded " + card->getName() + " (hand limit).");
    }
}

std::vector<ZoneLocation> GameManager::getControlledMonstersOnField(int playerIdx) const {
    std::vector<ZoneLocation> monsters;
    for (int i = 0; i < 5; ++i) {
        if (!field.isMMZEmpty(playerIdx, i)) {
            monsters.push_back({ZoneType::MAIN_MONSTER, playerIdx, i});
        }
    }
    for (int e = 0; e < 2; ++e) {
        if (field.getEMZController(e) == playerIdx && !field.isEMZEmpty(e)) {
            monsters.push_back({ZoneType::EXTRA_MONSTER, playerIdx, e});
        }
    }
    return monsters;
}

ZoneLocation GameManager::promptZoneChoice(const std::vector<ZoneLocation>& availableZones) {
    if (availableZones.empty()) return {ZoneType::MAIN_MONSTER, -1, -1};
    if (availableZones.size() == 1) return availableZones[0];
    std::vector<std::string> labels;
    for (const auto& z : availableZones) {
        labels.push_back(std::string(z.type == ZoneType::MAIN_MONSTER ? "Main Monster Zone " : "Extra Monster Zone ") +
                         std::to_string(z.index + 1));
    }
    int choice = pickFrom(currentPlayerIdx, "Choose a zone (Main Monster Zone 1 = leftmost on your side):", labels, "Cancel");
    if (choice < 0) return {ZoneType::MAIN_MONSTER, -1, -1};
    return availableZones[choice];
}

bool GameManager::handleMainPhase(bool isMainPhase2) {
    Player& current = getCurrentPlayer();
    bool goToBattle = false;

    bool inMainPhase = true;
    while (inMainPhase && running) {
        redraw();

        if (!Console::interactive()) {
            std::cout << "Turn: " << turnCount << " | Player: " << current.getName()
                      << " | Normal Summons Left: " << current.getNormalSummonsLeft() << "\n";
            std::cout << "---------------------------------------------------\n";
        }
        // Battle Phase is only possible from Main Phase 1, and never on the very first turn of the duel.
        const bool canBattle = !isMainPhase2 && turnCount > 1;
        std::vector<std::string> menu = {
            "1. Normal Summon / Set a Monster",
            "2. Special Summon from Extra Deck (Fusion / Synchro / Xyz / Link)",
            "3. Change Battle Position / Flip Summon",
            "4. Activate Card / Effect (Spells, Traps, monster effects)",
            "5. Set a Spell / Trap",
            "6. View hand & Extra Deck as a text list"};
        std::vector<int> values = {1, 2, 3, 4, 5, 6};
        if (canBattle) { menu.push_back("7. Proceed to Battle Phase"); values.push_back(7); }
        menu.push_back(isMainPhase2 ? "8. End Turn" : "8. End Turn (go straight to the End Phase)");
        values.push_back(8);
        menu.push_back("0. Surrender / Quit Game");
        values.push_back(0);

        int action = -1;
        if (Console::interactive()) {
            // The field is live here: W/A/S/D hop over the cards, arrows + Enter (or the number) pick an action.
            Console::hideCursor(true);
            if (menuCursor >= static_cast<int>(menu.size())) menuCursor = 0;
            for (;;) {
                std::vector<std::string> lines = screenLines(currentPlayerIdx, true);
                lines.push_back("Turn: " + std::to_string(turnCount) + " | Player: " + current.getName() +
                                " | Normal Summons Left: " + std::to_string(current.getNormalSummonsLeft()));
                lines.push_back("Up/Down + Enter (or the number key): choose an action     W/A/S/D: look at the cards   E: open Graveyard/Extra Deck");
                for (size_t i = 0; i < menu.size(); ++i) lines.push_back(menuLine(static_cast<int>(i) == menuCursor, menu[i]));
                Console::present(lines);
                auto k = Console::readKey();
                if (k.key == Console::Key::Eof) { running = false; break; }
                if (k.key == Console::Key::Up) { menuCursor = (menuCursor + static_cast<int>(menu.size()) - 1) % static_cast<int>(menu.size()); continue; }
                if (k.key == Console::Key::Down) { menuCursor = (menuCursor + 1) % static_cast<int>(menu.size()); continue; }
                if (k.key == Console::Key::Enter) { action = values[menuCursor]; break; }
                if (k.key == Console::Key::Char) {
                    for (size_t i = 0; i < values.size(); ++i)
                        if (k.ch == static_cast<char>('0' + values[i])) { action = values[i]; menuCursor = static_cast<int>(i); }
                    if (action >= 0) break;
                    CardBrowser::handleKey(field, player1, player2, currentPlayerIdx, cursor, k);
                }
            }
            Console::hideCursor(false);
            if (action < 0) continue;
            redraw();   // wipe the menu text: the follow-up prompts appear in its place instead of below it
        } else {
            for (const auto& line : menu) std::cout << line << "\n";
            std::cout << "Choose action: ";
            if (!readInt(action)) {
                if (running) addLog("Please enter a number from the menu.");
                continue;
            }
        }

        switch (action) {
            case 1:
                promptNormalSummon();
                break;
            case 2:
                promptExtraDeckSummon();
                break;
            case 3:
                promptChangePosition();
                break;
            case 4:
                promptActivateEffect();
                break;
            case 5:
                promptSetSpellTrap();
                break;
            case 6:
                viewHandAndFieldCards();
                break;
            case 7:
                if (!canBattle) { addLog("You cannot enter the Battle Phase now."); break; }
                goToBattle = true;
                inMainPhase = false;
                break;
            case 8:
                inMainPhase = false;
                break;
            case 0:
                inMainPhase = false;
                running = false;
                addLog(current.getName() + " surrendered! " + getOpponentPlayer().getName() + " WINS!");
                break;
            default:
                addLog("Invalid action choice.");
                break;
        }
    }
    return goToBattle;
}

void GameManager::promptNormalSummon() {
    Player& current = getCurrentPlayer();
    if (current.getNormalSummonsLeft() <= 0) {
        notify("[ERROR] You have already used your Normal Summon / Set this turn.");
        return;
    }

    const auto& hand = current.getHand();
    std::vector<size_t> monsterIndices;
    std::vector<std::string> labels;
    for (size_t i = 0; i < hand.size(); ++i) {
        if (hand[i]->getType() != CardType::MONSTER) continue;
        auto m = std::dynamic_pointer_cast<MonsterCard>(hand[i]);
        if (m && m->canBeNormalSummoned()) {
            monsterIndices.push_back(i);
            labels.push_back(m->getName() + " (Lv " + std::to_string(m->getLevel()) + ", " + std::to_string(m->getAtk()) + "/" +
                             std::to_string(m->getDef()) + ") [Tributes needed: " + std::to_string(SummonEngine::getRequiredTributes(*m)) + "]");
        }
    }
    if (monsterIndices.empty()) {
        notify("No monsters in hand eligible for Normal Summon.");
        return;
    }

    int choice = pickFrom(currentPlayerIdx, "Select a monster from your hand to Normal Summon / Set:", labels, "Cancel");
    if (choice < 0) { notify("Action cancelled."); return; }

    auto cardToSummon = std::dynamic_pointer_cast<MonsterCard>(hand[monsterIndices[choice]]);
    int reqTributes = SummonEngine::getRequiredTributes(*cardToSummon);

    // Tributes selection
    std::vector<ZoneLocation> tributes;
    auto controlledMonsters = getControlledMonstersOnField(currentPlayerIdx);
    if (reqTributes > 0) {
        if (static_cast<int>(controlledMonsters.size()) < reqTributes) {
            notify("[ERROR] Not enough monsters on field to tribute (Need " + std::to_string(reqTributes) +
                   ", have " + std::to_string(controlledMonsters.size()) + ").");
            return;
        }
        std::vector<std::string> tl;
        for (const auto& z : controlledMonsters) {
            tl.push_back(field.getMonsterSlot(z)->getCard()->getName() + " in " +
                         (z.type == ZoneType::MAIN_MONSTER ? "Main Monster Zone " : "Extra Monster Zone ") + std::to_string(z.index + 1));
        }
        std::vector<int> picked;
        if (!pickMany(currentPlayerIdx, cardToSummon->getName() + " needs " + std::to_string(reqTributes) +
                      " tribute(s). Select the monsters to tribute:", tl, reqTributes, reqTributes, picked) ||
            static_cast<int>(picked.size()) != reqTributes) {
            notify("Summon cancelled.");
            return;
        }
        for (int i : picked) tributes.push_back(controlledMonsters[i]);
    }

    // Position choice
    int posChoice = pickFrom(currentPlayerIdx, "Position:", {"Face-up Attack (Normal Summon)", "Face-down Defense (Set)"}, "Cancel");
    if (posChoice < 0) { notify("Summon cancelled."); return; }
    BattlePosition pos = (posChoice == 1) ? BattlePosition::FACEDOWN_DEFENSE : BattlePosition::FACEUP_ATTACK;

    // Target MMZ choice (a zone freed by a tribute counts)
    std::vector<ZoneLocation> availableMMZs;
    for (int i = 0; i < 5; ++i) {
        bool free = field.isMMZEmpty(currentPlayerIdx, i);
        for (const auto& tr : tributes)
            if (tr.type == ZoneType::MAIN_MONSTER && tr.playerIndex == currentPlayerIdx && tr.index == i) free = true;
        if (free) availableMMZs.push_back({ZoneType::MAIN_MONSTER, currentPlayerIdx, i});
    }
    if (availableMMZs.empty()) {
        notify("[ERROR] No Main Monster Zones available.");
        return;
    }
    ZoneLocation dest = promptZoneChoice(availableMMZs);
    if (dest.index < 0) { notify("Summon cancelled."); return; }

    auto result = SummonEngine::performNormalSummon(current, field, currentPlayerIdx, cardToSummon,
                                                   dest.index, pos, tributes, turnCount);
    notify(result.message);
    if (result.success && pos == BattlePosition::FACEUP_ATTACK) {
        GameEvent ev;
        ev.type = EventType::NORMAL_SUMMON;
        ev.playerIdx = currentPlayerIdx;
        ev.card = cardToSummon;
        processEvent(ev);
    }
}

void GameManager::promptExtraDeckSummon() {
    Player& current = getCurrentPlayer();
    const auto& extraDeck = current.getExtraDeck();
    if (extraDeck.empty()) {
        notify("Your Extra Deck is empty.");
        return;
    }
    std::vector<std::string> labels;
    for (const auto& c : extraDeck) {
        auto m = std::dynamic_pointer_cast<MonsterCard>(c);
        labels.push_back(m ? "[" + m->getCategoryString() + "] " + m->getName() : c->getName());
    }
    int choice = pickFrom(currentPlayerIdx, "Select an Extra Deck monster to summon:", labels, "Cancel");
    if (choice < 0) { notify("Cancelled."); return; }

    auto monster = std::dynamic_pointer_cast<MonsterCard>(extraDeck[choice]);
    if (!monster) return;

    switch (monster->getCategory()) {
        case MonsterCategory::FUSION:  executeFusionSummonPrompt(monster); break;
        case MonsterCategory::SYNCHRO: executeSynchroSummonPrompt(monster); break;
        case MonsterCategory::XYZ:     executeXyzSummonPrompt(monster); break;
        case MonsterCategory::LINK:    executeLinkSummonPrompt(monster); break;
        default: notify("Unsupported summon category."); break;
    }
}

void GameManager::executeFusionSummonPrompt(std::shared_ptr<MonsterCard> fusionMonster) {
    Player& current = getCurrentPlayer();
    const std::string head = "FUSION SUMMON: " + fusionMonster->getName() + " - ";

    // Hand materials selection
    const auto& hand = current.getHand();
    std::vector<std::shared_ptr<Card>> handMats;
    {
        std::vector<std::string> labels;
        for (const auto& c : hand) labels.push_back(c->getName());
        std::vector<int> picked;
        if (!labels.empty()) {
            if (!pickMany(currentPlayerIdx, head + "select materials from your hand (none is fine):", labels, 0, labels.size(), picked)) {
                notify("Cancelled.");
                return;
            }
            for (int i : picked) handMats.push_back(hand[i]);
        }
    }

    // Field materials selection
    auto controlled = getControlledMonstersOnField(currentPlayerIdx);
    std::vector<ZoneLocation> fieldMats;
    if (!controlled.empty()) {
        std::vector<std::string> labels;
        for (const auto& z : controlled) labels.push_back(field.getMonsterSlot(z)->getCard()->getName());
        std::vector<int> picked;
        if (!pickMany(currentPlayerIdx, head + "select materials from your field (none is fine):", labels, 0, labels.size(), picked)) {
            notify("Cancelled.");
            return;
        }
        for (int i : picked) fieldMats.push_back(controlled[i]);
    }

    if (handMats.size() + fieldMats.size() < 2) {
        notify("[ERROR] Fusion Summon requires at least 2 materials.");
        return;
    }

    // Zones are computed AFTER the chosen field materials leave the field (MR5)
    auto validZones = SummonEngine::getZonesAfterRemoval(field, currentPlayerIdx, MonsterCategory::FUSION, fieldMats);
    if (validZones.empty()) {
        notify("[ERROR] No available zones on field for Fusion Summon.");
        return;
    }

    ZoneLocation dest = promptZoneChoice(validZones);
    if (dest.index == -1) { notify("Cancelled."); return; }

    int pChoice = pickFrom(currentPlayerIdx, "Position:", {"Face-up Attack", "Face-up Defense"}, "Cancel");
    if (pChoice < 0) { notify("Cancelled."); return; }
    BattlePosition pos = (pChoice == 1) ? BattlePosition::FACEUP_DEFENSE : BattlePosition::FACEUP_ATTACK;

    auto res = SummonEngine::performFusionSummon(current, field, currentPlayerIdx, fusionMonster,
                                                 dest, pos, handMats, fieldMats, turnCount);
    notify(res.message);
    if (res.success) {
        GameEvent ev;
        ev.type = EventType::SPECIAL_SUMMON;
        ev.playerIdx = currentPlayerIdx;
        ev.card = fusionMonster;
        processEvent(ev);
    }
}

void GameManager::executeSynchroSummonPrompt(std::shared_ptr<MonsterCard> synchroMonster) {
    Player& current = getCurrentPlayer();
    const std::string head = "SYNCHRO SUMMON: " + synchroMonster->getName() + " (Level " + std::to_string(synchroMonster->getLevel()) + ") - ";

    auto controlled = getControlledMonstersOnField(currentPlayerIdx);
    if (controlled.size() < 2) {
        notify("[ERROR] Need at least 1 Tuner and 1 Non-Tuner on the field.");
        return;
    }

    std::vector<size_t> tunerIndices, nonTunerIndices;
    for (size_t i = 0; i < controlled.size(); ++i) {
        const MonsterSlot* s = field.getMonsterSlot(controlled[i]);
        if (s->getCard()->isTuner()) tunerIndices.push_back(i);
        else nonTunerIndices.push_back(i);
    }
    if (tunerIndices.empty() || nonTunerIndices.empty()) {
        notify("[ERROR] You must control at least 1 face-up Tuner and 1 face-up Non-Tuner.");
        return;
    }

    std::vector<std::string> tl;
    for (size_t i : tunerIndices) {
        const auto* s = field.getMonsterSlot(controlled[i]);
        tl.push_back(s->getCard()->getName() + " (Level " + std::to_string(s->getCard()->getLevel()) + ")");
    }
    int tChoice = pickFrom(currentPlayerIdx, head + "select the Tuner monster:", tl, "Cancel");
    if (tChoice < 0) { notify("Cancelled."); return; }
    ZoneLocation tunerLoc = controlled[tunerIndices[tChoice]];

    std::vector<std::string> nl;
    for (size_t i : nonTunerIndices) {
        const auto* s = field.getMonsterSlot(controlled[i]);
        nl.push_back(s->getCard()->getName() + " (Level " + std::to_string(s->getCard()->getLevel()) + ")");
    }
    std::vector<int> picked;
    if (!pickMany(currentPlayerIdx, head + "select the Non-Tuner monster(s):", nl, 1, nl.size(), picked)) {
        notify("Cancelled.");
        return;
    }
    std::vector<ZoneLocation> nonTunerLocs;
    for (int i : picked) nonTunerLocs.push_back(controlled[nonTunerIndices[i]]);

    // Zones the materials vacate are usable too
    std::vector<ZoneLocation> removed = nonTunerLocs;
    removed.push_back(tunerLoc);
    auto validZones = SummonEngine::getZonesAfterRemoval(field, currentPlayerIdx, MonsterCategory::SYNCHRO, removed);

    ZoneLocation dest = promptZoneChoice(validZones);
    if (dest.index == -1) { notify("Cancelled."); return; }

    int pChoice = pickFrom(currentPlayerIdx, "Position:", {"Face-up Attack", "Face-up Defense"}, "Cancel");
    if (pChoice < 0) { notify("Cancelled."); return; }
    BattlePosition pos = (pChoice == 1) ? BattlePosition::FACEUP_DEFENSE : BattlePosition::FACEUP_ATTACK;

    auto res = SummonEngine::performSynchroSummon(current, field, currentPlayerIdx, synchroMonster,
                                                  dest, pos, tunerLoc, nonTunerLocs, turnCount);
    notify(res.message);
    if (res.success) {
        GameEvent ev;
        ev.type = EventType::SPECIAL_SUMMON;
        ev.playerIdx = currentPlayerIdx;
        ev.card = synchroMonster;
        processEvent(ev);
    }
}

void GameManager::executeXyzSummonPrompt(std::shared_ptr<MonsterCard> xyzMonster) {
    Player& current = getCurrentPlayer();
    auto controlled = getControlledMonstersOnField(currentPlayerIdx);
    std::vector<size_t> eligible;
    for (size_t i = 0; i < controlled.size(); ++i) {
        const MonsterSlot* s = field.getMonsterSlot(controlled[i]);
        if (s->getCard()->getLevel() == xyzMonster->getRank()) eligible.push_back(i);
    }
    if (eligible.size() < 2) {
        notify("[ERROR] Need at least 2 monsters with Level " + std::to_string(xyzMonster->getRank()) +
               " on field (Found " + std::to_string(eligible.size()) + ").");
        return;
    }

    std::vector<std::string> labels;
    for (size_t i : eligible) labels.push_back(field.getMonsterSlot(controlled[i])->getCard()->getName());
    std::vector<int> picked;
    if (!pickMany(currentPlayerIdx, "XYZ SUMMON: " + xyzMonster->getName() + " (Rank " + std::to_string(xyzMonster->getRank()) +
                  ") - select the Level " + std::to_string(xyzMonster->getRank()) + " monsters to overlay:", labels, 2, labels.size(), picked)) {
        notify("Cancelled.");
        return;
    }
    std::vector<ZoneLocation> materials;
    for (int i : picked) materials.push_back(controlled[eligible[i]]);
    if (materials.size() < 2) {
        notify("[ERROR] Xyz Summon requires at least 2 materials.");
        return;
    }
    auto validZones = SummonEngine::getZonesAfterRemoval(field, currentPlayerIdx, MonsterCategory::XYZ, materials);

    ZoneLocation dest = promptZoneChoice(validZones);
    if (dest.index == -1) { notify("Cancelled."); return; }

    int pChoice = pickFrom(currentPlayerIdx, "Position:", {"Face-up Attack", "Face-up Defense"}, "Cancel");
    if (pChoice < 0) { notify("Cancelled."); return; }
    BattlePosition pos = (pChoice == 1) ? BattlePosition::FACEUP_DEFENSE : BattlePosition::FACEUP_ATTACK;

    auto res = SummonEngine::performXyzSummon(current, field, currentPlayerIdx, xyzMonster,
                                              dest, pos, materials, turnCount);
    notify(res.message);
    if (res.success) {
        GameEvent ev;
        ev.type = EventType::SPECIAL_SUMMON;
        ev.playerIdx = currentPlayerIdx;
        ev.card = xyzMonster;
        processEvent(ev);
    }
}

void GameManager::executeLinkSummonPrompt(std::shared_ptr<MonsterCard> linkMonster) {
    Player& current = getCurrentPlayer();
    auto controlled = getControlledMonstersOnField(currentPlayerIdx);
    if (controlled.empty()) {
        notify("[ERROR] You have no monsters on the field to use as Link materials.");
        return;
    }

    std::vector<std::string> labels;
    for (const auto& z : controlled) {
        const auto* s = field.getMonsterSlot(z);
        int linkVal = (s->getCard()->getCategory() == MonsterCategory::LINK) ? s->getCard()->getLinkRating() : 1;
        labels.push_back(s->getCard()->getName() + " [counts as 1" + (linkVal > 1 ? (" or " + std::to_string(linkVal)) : "") + " Link material]");
    }
    std::vector<int> picked;
    if (!pickMany(currentPlayerIdx, "LINK SUMMON: " + linkMonster->getName() + " (LINK-" + std::to_string(linkMonster->getLinkRating()) +
                  ") - select the Link Materials:", labels, 1, labels.size(), picked)) {
        notify("Cancelled.");
        return;
    }
    std::vector<ZoneLocation> materials;
    for (int i : picked) materials.push_back(controlled[i]);

    // Master Rule 5: Link Monsters must be summoned to EMZ or zone pointed to by Link arrow
    if (materials.empty()) {
        notify("[ERROR] Select at least 1 Link Material.");
        return;
    }
    auto validZones = SummonEngine::getZonesAfterRemoval(field, currentPlayerIdx, MonsterCategory::LINK, materials);
    if (validZones.empty()) {
        notify("[ERROR] No available Extra Monster Zone or Link Arrow pointing to your zones!");
        return;
    }

    ZoneLocation dest = promptZoneChoice(validZones);
    if (dest.index == -1) { notify("Cancelled."); return; }

    auto res = SummonEngine::performLinkSummon(current, field, currentPlayerIdx, linkMonster,
                                               dest, materials, turnCount);
    notify(res.message);
    if (res.success) {
        GameEvent ev;
        ev.type = EventType::SPECIAL_SUMMON;
        ev.playerIdx = currentPlayerIdx;
        ev.card = linkMonster;
        processEvent(ev);
    }
}

void GameManager::promptChangePosition() {
    auto controlled = getControlledMonstersOnField(currentPlayerIdx);
    if (controlled.empty()) {
        notify("No monsters on your field.");
        return;
    }
    std::vector<std::string> labels;
    for (const auto& z : controlled) {
        const auto* s = field.getMonsterSlot(z);
        std::string posStr = (s->getPosition() == BattlePosition::FACEUP_ATTACK) ? "Face-up Attack" :
                             (s->getPosition() == BattlePosition::FACEUP_DEFENSE ? "Face-up Defense" : "Face-down Defense (Set)");
        labels.push_back(s->getCard()->getName() + " [" + posStr + "]");
    }
    int choice = pickFrom(currentPlayerIdx, "Select a monster to change its battle position:", labels, "Cancel");
    if (choice < 0) return;

    int pChoice = pickFrom(currentPlayerIdx, "Change to:", {"Face-up Attack", "Face-up Defense"}, "Cancel");
    if (pChoice < 0) return;
    BattlePosition newPos = (pChoice == 1) ? BattlePosition::FACEUP_DEFENSE : BattlePosition::FACEUP_ATTACK;

    auto movedCard = field.getMonsterSlot(controlled[choice])->getCard();
    bool wasFaceDown = field.getMonsterSlot(controlled[choice])->getPosition() == BattlePosition::FACEDOWN_DEFENSE;
    auto res = SummonEngine::changeBattlePosition(getCurrentPlayer(), field, currentPlayerIdx,
                                                  controlled[choice], newPos, turnCount);
    notify(res.message);
    if (res.success && wasFaceDown) {
        GameEvent ev;
        ev.type = EventType::FLIP_SUMMON;
        ev.playerIdx = currentPlayerIdx;
        ev.card = movedCard;
        processEvent(ev);
    }
}

// ======================================================================================================================
// Card-centred interface
// ======================================================================================================================
static bool zoneOfCard(const Card& c, ZoneLocation& out) {
    CardLocation l = c.getLocation();
    if (l.type == LocationType::MAIN_MONSTER_ZONE) { out = {ZoneType::MAIN_MONSTER, l.playerIdx, l.zoneIdx}; return true; }
    if (l.type == LocationType::EXTRA_MONSTER_ZONE) { out = {ZoneType::EXTRA_MONSTER, l.playerIdx, l.zoneIdx}; return true; }
    return false;
}

void GameManager::doActivate(const Option& o) {
    if (!activateEffect(currentPlayerIdx, o, nullptr)) {
        notify("Activation cancelled.");
        return;
    }
    runChainBuilding(1 - currentPlayerIdx, nullptr);   // the opponent may respond first, then the chain resolves
}

void GameManager::doNormalSummon(std::shared_ptr<MonsterCard> card, bool setIt) {
    Player& current = getCurrentPlayer();
    if (current.getNormalSummonsLeft() <= 0) {
        notify("[ERROR] You have already used your Normal Summon / Set this turn.");
        return;
    }
    int reqTributes = SummonEngine::getRequiredTributes(*card);
    std::vector<ZoneLocation> tributes;
    auto controlled = getControlledMonstersOnField(currentPlayerIdx);
    if (reqTributes > 0) {
        if (static_cast<int>(controlled.size()) < reqTributes) {
            notify("[ERROR] Not enough monsters on field to tribute (Need " + std::to_string(reqTributes) + ").");
            return;
        }
        std::vector<std::string> tl;
        for (const auto& z : controlled) {
            tl.push_back(field.getMonsterSlot(z)->getCard()->getName() + " in " +
                         (z.type == ZoneType::MAIN_MONSTER ? "Main Monster Zone " : "Extra Monster Zone ") + std::to_string(z.index + 1));
        }
        std::vector<int> picked;
        if (!pickMany(currentPlayerIdx, card->getName() + " needs " + std::to_string(reqTributes) +
                      " tribute(s). Select the monsters to tribute:", tl, reqTributes, reqTributes, picked) ||
            static_cast<int>(picked.size()) != reqTributes) {
            notify("Summon cancelled.");
            return;
        }
        for (int i : picked) tributes.push_back(controlled[i]);
    }
    BattlePosition pos = setIt ? BattlePosition::FACEDOWN_DEFENSE : BattlePosition::FACEUP_ATTACK;

    std::vector<ZoneLocation> availableMMZs;
    for (int i = 0; i < 5; ++i) {
        bool free = field.isMMZEmpty(currentPlayerIdx, i);
        for (const auto& tr : tributes)
            if (tr.type == ZoneType::MAIN_MONSTER && tr.playerIndex == currentPlayerIdx && tr.index == i) free = true;
        if (free) availableMMZs.push_back({ZoneType::MAIN_MONSTER, currentPlayerIdx, i});
    }
    if (availableMMZs.empty()) {
        notify("[ERROR] No Main Monster Zones available.");
        return;
    }
    ZoneLocation dest = promptZoneChoice(availableMMZs);
    if (dest.index < 0) { notify("Summon cancelled."); return; }

    auto result = SummonEngine::performNormalSummon(current, field, currentPlayerIdx, card, dest.index, pos, tributes, turnCount);
    notify(result.message);
    if (result.success && pos == BattlePosition::FACEUP_ATTACK) {
        GameEvent ev;
        ev.type = EventType::NORMAL_SUMMON;
        ev.playerIdx = currentPlayerIdx;
        ev.card = card;
        processEvent(ev);
    }
}

void GameManager::doSetSpellTrap(std::shared_ptr<Card> card) {
    std::array<Player*, 2> players = {&player1, &player2};
    std::vector<int> freeZones;
    for (int i = 0; i < 5; ++i) if (field.isSTZEmpty(currentPlayerIdx, i)) freeZones.push_back(i);
    if (freeZones.empty()) {
        notify("[ERROR] You have no free Spell/Trap Zone.");
        return;
    }
    int zone = freeZones[0];
    if (freeZones.size() > 1) {
        std::vector<std::string> opts;
        for (int z : freeZones) opts.push_back("Spell & Trap Zone " + std::to_string(z + 1));
        int zi = choose(currentPlayerIdx, "Set \"" + card->getName() + "\" in which zone? (1 = leftmost on your side)", opts, true);
        if (zi < 0) { notify("Cancelled."); return; }
        zone = freeZones[zi];
    }
    auto r = CardMovementManager::moveCard(players, field, card, CardLocation(LocationType::SPELL_TRAP_ZONE, currentPlayerIdx, zone),
                                           DeckPlacement::SHUFFLE, BattlePosition::FACEUP_ATTACK, /*isSet=*/true, turnCount);
    if (!r.success) {
        notify("[ERROR] " + r.message);
        return;
    }
    card->setTurnPlaced(turnCount);
    notify("Set a card in Spell & Trap Zone " + std::to_string(zone + 1) + ".");
}

void GameManager::doChangePosition(ZoneLocation loc, BattlePosition newPos) {
    auto movedCard = field.getMonsterSlot(loc)->getCard();
    bool wasFaceDown = field.getMonsterSlot(loc)->getPosition() == BattlePosition::FACEDOWN_DEFENSE;
    auto res = SummonEngine::changeBattlePosition(getCurrentPlayer(), field, currentPlayerIdx, loc, newPos, turnCount);
    notify(res.message);
    if (res.success && wasFaceDown) {
        GameEvent ev;
        ev.type = EventType::FLIP_SUMMON;
        ev.playerIdx = currentPlayerIdx;
        ev.card = movedCard;
        processEvent(ev);
    }
}

void GameManager::doAttack(ZoneLocation attackerLoc) {
    Player& opponent = getOpponentPlayer();
    if (BattleEngine::canDirectAttack(field, getOpponentPlayerIdx())) {
        if (confirm(currentPlayerIdx, opponent.getName() + " controls no monsters! Declare a Direct Attack?")) {
            performAttack(attackerLoc, true, {});
        }
        return;
    }
    auto validTargets = BattleEngine::getValidAttackTargets(field, getOpponentPlayerIdx());
    std::vector<std::string> tl;
    for (const auto& z : validTargets) {
        const auto* defSlot = field.getMonsterSlot(z);
        std::string zn = std::string(z.type == ZoneType::MAIN_MONSTER ? "Main Monster Zone " : "Extra Monster Zone ") + std::to_string(z.index + 1);
        if (defSlot->getPosition() == BattlePosition::FACEDOWN_DEFENSE) tl.push_back("[Face-down Set monster] in " + zn);
        else if (defSlot->getPosition() == BattlePosition::FACEUP_DEFENSE)
            tl.push_back(defSlot->getCard()->getName() + " (DEF " + std::to_string(defSlot->getCard()->getDef()) + ") in " + zn);
        else tl.push_back(defSlot->getCard()->getName() + " (ATK " + std::to_string(defSlot->getCard()->getAtk()) + ") in " + zn);
    }
    int t = pickFrom(currentPlayerIdx, "Select the target monster to attack:", tl, "Cancel");
    if (t < 0) { notify("Attack cancelled."); return; }
    performAttack(attackerLoc, false, validTargets[t]);
}

void GameManager::doExtraDeckSummon(std::shared_ptr<MonsterCard> monster) {
    switch (monster->getCategory()) {
        case MonsterCategory::FUSION:  executeFusionSummonPrompt(monster); break;
        case MonsterCategory::SYNCHRO: executeSynchroSummonPrompt(monster); break;
        case MonsterCategory::XYZ:     executeXyzSummonPrompt(monster); break;
        case MonsterCategory::LINK:    executeLinkSummonPrompt(monster); break;
        default: notify("Unsupported summon category."); break;
    }
}

// Everything the current player can do with this one card right now.
std::vector<GameManager::Action> GameManager::buildActions(const std::shared_ptr<Card>& c, Phase ph) {
    std::vector<Action> out;
    if (!c) return out;
    CardLocation loc = c->getLocation();
    if (loc.playerIdx != currentPlayerIdx) return out;
    const bool mainPhase = ph == Phase::MAIN_PHASE_1 || ph == Phase::MAIN_PHASE_2;
    Player& current = getCurrentPlayer();
    auto monster = std::dynamic_pointer_cast<MonsterCard>(c);

    // Summon / Set / position / attack
    if (loc.type == LocationType::HAND && mainPhase) {
        if (monster) {
            if (monster->canBeNormalSummoned() && current.getNormalSummonsLeft() > 0) {
                int req = SummonEngine::getRequiredTributes(*monster);
                if (static_cast<int>(getControlledMonstersOnField(currentPlayerIdx).size()) >= req) {
                    std::string t = req > 0 ? " (tribute " + std::to_string(req) + ")" : "";
                    out.push_back({(req > 0 ? "Tribute Summon" : "Normal Summon") + t, [this, monster] { doNormalSummon(monster, false); }});
                    out.push_back({"Set", [this, monster] { doNormalSummon(monster, true); }});
                }
            }
        } else {
            auto sp = std::dynamic_pointer_cast<SpellCard>(c);
            bool fieldSpell = sp && sp->getSpellType() == SpellType::FIELD;
            if (!fieldSpell) out.push_back({"Set", [this, c] { doSetSpellTrap(c); }});
        }
    } else if (monster && mainPhase) {
        ZoneLocation z;
        if (zoneOfCard(*c, z)) {
            const MonsterSlot* slot = field.getMonsterSlot(z);
            if (slot && !slot->isEmpty() && slot->getTurnSummoned() != turnCount && !slot->hasAttackedThisTurn() &&
                !slot->hasChangedPositionThisTurn()) {
                BattlePosition pos = slot->getPosition();
                if (pos == BattlePosition::FACEDOWN_DEFENSE)
                    out.push_back({"Flip Summon", [this, z] { doChangePosition(z, BattlePosition::FACEUP_ATTACK); }});
                else if (pos == BattlePosition::FACEUP_ATTACK && monster->getCategory() != MonsterCategory::LINK)
                    out.push_back({"Change to Defense Position", [this, z] { doChangePosition(z, BattlePosition::FACEUP_DEFENSE); }});
                else if (pos == BattlePosition::FACEUP_DEFENSE)
                    out.push_back({"Change to Attack Position", [this, z] { doChangePosition(z, BattlePosition::FACEUP_ATTACK); }});
            }
        }
    } else if (monster && ph == Phase::BATTLE_PHASE) {
        ZoneLocation z;
        if (zoneOfCard(*c, z)) {
            for (const auto& a : BattleEngine::getEligibleAttackers(field, currentPlayerIdx, turnCount)) {
                if (a.type == z.type && a.index == z.index) {
                    out.push_back({"Attack", [this, z] { doAttack(z); }});
                    break;
                }
            }
        }
    } else if (monster && loc.type == LocationType::EXTRA_DECK_FACEDOWN && mainPhase) {
        out.push_back({"Special Summon (" + monster->getCategoryString() + ")", [this, monster] { doExtraDeckSummon(monster); }});
    }

    // Effects
    for (const auto& o : collectActivatable(currentPlayerIdx, nullptr, false)) {
        if (o.card != c) continue;
        out.push_back({"Activate: " + o.effect->getDescription(), [this, o] { doActivate(o); }});
    }
    return out;
}

static std::string actionLine(bool selected, const std::string& label) {
    return std::string(selected ? "\033[1;30;103m > " : "   ") + Console::fit(label, 170, true) + "\033[0m";
}

// Graveyard / Banished / Extra Deck: the cards in a horizontal strip, A/D to move, Up/Down + Enter for the card's actions.
void GameManager::pileLoop(const std::string& title, const std::vector<std::shared_ptr<Card>>& cards, Phase ph) {
    if (cards.empty()) { notify(title + " is empty."); return; }
    int sel = 0, optCur = 0, lastSel = -1;
    const int n = static_cast<int>(cards.size());
    Console::hideCursor(true);
    for (;;) {
        std::vector<Action> actions = buildActions(cards[sel], ph);
        if (sel != lastSel) { optCur = 0; lastSel = sel; }
        if (optCur >= static_cast<int>(actions.size())) optCur = std::max(0, static_cast<int>(actions.size()) - 1);
        std::vector<std::string> lines;
        lines.push_back("=== " + title + " ===   TURN " + std::to_string(turnCount) + " | " + phaseName(currentPhase));
        std::vector<std::string> log(eventLog.begin(), eventLog.end());
        auto body = CardBrowser::strip(title, cards, sel, &log);
        lines.insert(lines.end(), body.begin(), body.end());
        lines.push_back(std::string(178, '-'));
        lines.push_back("A/D (or W/S): move over the cards   Up/Down + Enter: choose an action   Esc: back");
        if (actions.empty()) lines.push_back("\033[90mNo action is available for " + cards[sel]->getName() + " right now.\033[0m");
        else {
            lines.push_back("Actions for \033[1m" + cards[sel]->getName() + "\033[0m:");
            for (size_t i = 0; i < actions.size(); ++i) lines.push_back(actionLine(static_cast<int>(i) == optCur, actions[i].label));
        }
        Console::present(lines);

        auto k = Console::readKey();
        if (k.key == Console::Key::Eof) { running = false; break; }
        if (k.key == Console::Key::Esc || k.key == Console::Key::Backspace) break;
        if (k.key == Console::Key::Up && !actions.empty()) optCur = (optCur + static_cast<int>(actions.size()) - 1) % static_cast<int>(actions.size());
        else if (k.key == Console::Key::Down && !actions.empty()) optCur = (optCur + 1) % static_cast<int>(actions.size());
        else if (k.key == Console::Key::Enter && !actions.empty()) {
            Console::hideCursor(false);
            actions[optCur].run();
            checkGameEnd();
            return;   // the board changed: back to the field
        } else if (k.key == Console::Key::Char) {
            switch (k.ch) {
                case 'a': case 'A': if (sel > 0) --sel; break;
                case 'd': case 'D': if (sel + 1 < n) ++sel; break;
                case 'w': case 'W': if (sel - 7 >= 0) sel -= 7; break;
                case 's': case 'S': if (sel + 7 < n) sel += 7; break;
                default: break;
            }
        }
    }
    Console::hideCursor(false);
}

GameManager::PhaseExit GameManager::interactivePhase(Phase ph) {
    currentPhase = ph;
    if (ph == Phase::BATTLE_PHASE &&
        BattleEngine::getEligibleAttackers(field, currentPlayerIdx, turnCount).empty()) {
        addLog("No monster can attack: skipping the Battle Phase.");
        return PhaseExit::Main2;
    }
    int optCur = 0;
    std::shared_ptr<Card> lastCard;
    while (running) {
        Player& current = getCurrentPlayer();
        std::vector<std::string> lines = screenLines(currentPlayerIdx, true);
        auto picked = CardBrowser::pick(field, player1, player2, currentPlayerIdx, cursor);
        std::vector<Action> actions;
        if (picked.card && !picked.hidden) actions = buildActions(picked.card, ph);
        if (picked.card != lastCard) { optCur = 0; lastCard = picked.card; }
        if (optCur >= static_cast<int>(actions.size())) optCur = std::max(0, static_cast<int>(actions.size()) - 1);

        lines.push_back("Turn " + std::to_string(turnCount) + " | " + current.getName() + " | " + std::string(phaseName(currentPhase)) +
                        " | Normal Summons Left: " + std::to_string(current.getNormalSummonsLeft()));
        lines.push_back("W/A/S/D: move over the cards   Up/Down + Enter: choose an action   Enter on a pile: open it   P: change phase");
        if (picked.pile) {
            lines.push_back("\033[1mPress Enter to open this pile.\033[0m");
        } else if (!actions.empty()) {
            lines.push_back("Actions for \033[1m" + picked.card->getName() + "\033[0m:");
            for (size_t i = 0; i < actions.size(); ++i) lines.push_back(actionLine(static_cast<int>(i) == optCur, actions[i].label));
        } else if (picked.card && !picked.hidden) {
            lines.push_back("\033[90mNo action is available for " + picked.card->getName() + " right now.\033[0m");
        }
        Console::hideCursor(true);
        Console::present(lines);

        auto k = Console::readKey();
        if (k.key == Console::Key::Eof) { running = false; break; }
        if (k.key == Console::Key::Up && !actions.empty()) { optCur = (optCur + static_cast<int>(actions.size()) - 1) % static_cast<int>(actions.size()); continue; }
        if (k.key == Console::Key::Down && !actions.empty()) { optCur = (optCur + 1) % static_cast<int>(actions.size()); continue; }

        bool openPile = k.key == Console::Key::Enter && picked.pile;
        if (k.key == Console::Key::Char && (k.ch == 'e' || k.ch == 'E') && picked.pile) openPile = true;
        if (openPile) {
            const Player& owner = picked.pileOwner == 0 ? player1 : player2;
            std::string who = "Player " + std::to_string(picked.pileOwner + 1) + " ";
            if (picked.pile == 1) pileLoop(who + "Graveyard", owner.getGraveyard(), ph);
            else if (picked.pile == 3) pileLoop(who + "Banished", owner.getBanishedFaceUp(), ph);
            else {
                std::vector<std::shared_ptr<Card>> all = owner.getExtraDeck();
                for (const auto& x : owner.getExtraDeckFaceUp()) all.push_back(x);
                pileLoop(who + "Extra Deck", all, ph);
            }
            continue;
        }
        if (k.key == Console::Key::Enter) {
            if (!actions.empty()) {
                Console::hideCursor(false);
                actions[optCur].run();
                checkGameEnd();
                optCur = 0;
            }
            continue;
        }
        if (k.key == Console::Key::Char && (k.ch == 'p' || k.ch == 'P')) {
            std::vector<std::string> labels;
            std::vector<PhaseExit> exits;
            if (ph == Phase::MAIN_PHASE_1 && turnCount > 1) { labels.push_back("Go to the Battle Phase"); exits.push_back(PhaseExit::Battle); }
            if (ph == Phase::BATTLE_PHASE) { labels.push_back("Go to Main Phase 2"); exits.push_back(PhaseExit::Main2); }
            if (ph != Phase::MAIN_PHASE_2) { labels.push_back("End Turn (go to the End Phase)"); exits.push_back(PhaseExit::End); }
            else { labels.push_back("End Turn"); exits.push_back(PhaseExit::End); }
            labels.push_back("Surrender");
            exits.push_back(PhaseExit::Quit);
            int c = pickFrom(currentPlayerIdx, std::string("Change phase (currently ") + phaseName(ph) + "):", labels, "Back");
            if (c < 0) continue;
            if (exits[c] == PhaseExit::Quit) {
                if (confirm(currentPlayerIdx, "Surrender the duel?")) {
                    running = false;
                    addLog(current.getName() + " surrendered! " + getOpponentPlayer().getName() + " WINS!");
                    break;
                }
                continue;
            }
            Console::hideCursor(false);
            return exits[c];
        }
        if (k.key == Console::Key::Char) CardBrowser::handleKey(field, player1, player2, currentPlayerIdx, cursor, k, false);
    }
    Console::hideCursor(false);
    return PhaseExit::Quit;
}

static void printImplementationNote(const std::shared_ptr<Card>& c) {
    if (c->isScripted()) {
        std::cout << "  >> Effects implemented in this game.\n";
        return;
    }
    bool hasEffectText = c->getType() != CardType::MONSTER;
    if (auto m = std::dynamic_pointer_cast<MonsterCard>(c)) hasEffectText = m->getCategory() != MonsterCategory::NORMAL;
    if (hasEffectText) std::cout << "  >> Effects NOT implemented: plays as a card with stats only.\n";
}

void GameManager::viewHandAndFieldCards() {
    Player& current = getCurrentPlayer();
    std::cout << "\n==================== " << current.getName() << "'s HAND ====================\n";
    const auto& hand = current.getHand();
    for (size_t i = 0; i < hand.size(); ++i) {
        std::cout << "[" << i << "] ";
        hand[i]->printInfo();
        printImplementationNote(hand[i]);
    }

    std::cout << "\n==================== EXTRA DECK ====================\n";
    const auto& ed = current.getExtraDeck();
    for (size_t i = 0; i < ed.size(); ++i) {
        std::cout << "[" << i << "] ";
        ed[i]->printInfo();
        printImplementationNote(ed[i]);
    }
    pauseForEnter();
}

void GameManager::handleBattlePhase() {
    Player& current = getCurrentPlayer();
    Player& opponent = getOpponentPlayer();
    (void)current;

    bool inBattle = true;
    while (inBattle && running) {
        auto eligibleAttackers = BattleEngine::getEligibleAttackers(field, currentPlayerIdx, turnCount);

        if (eligibleAttackers.empty()) {
            notify("No eligible monsters to declare an attack.");
            inBattle = false;
            break;
        }

        std::vector<std::string> labels;
        for (const auto& z : eligibleAttackers) {
            const auto* s = field.getMonsterSlot(z);
            labels.push_back(s->getCard()->getName() + " (ATK " + std::to_string(s->getCard()->getAtk()) + ") in " +
                             (z.type == ZoneType::MAIN_MONSTER ? "Main Monster Zone " : "Extra Monster Zone ") + std::to_string(z.index + 1));
        }
        int choice = pickFrom(currentPlayerIdx, "BATTLE PHASE - choose a monster to attack with:", labels, "End Battle Phase");
        if (choice < 0) {
            inBattle = false;
            break;
        }

        ZoneLocation attackerLoc = eligibleAttackers[choice];

        bool canDirect = BattleEngine::canDirectAttack(field, getOpponentPlayerIdx());
        if (canDirect) {
            if (confirm(currentPlayerIdx, opponent.getName() + " controls no monsters! Declare a Direct Attack?")) {
                performAttack(attackerLoc, true, {});
            }
        } else {
            auto validTargets = BattleEngine::getValidAttackTargets(field, getOpponentPlayerIdx());
            std::vector<std::string> tl;
            for (const auto& z : validTargets) {
                const auto* defSlot = field.getMonsterSlot(z);
                std::string zn = std::string(z.type == ZoneType::MAIN_MONSTER ? "Main Monster Zone " : "Extra Monster Zone ") +
                                 std::to_string(z.index + 1);
                if (defSlot->getPosition() == BattlePosition::FACEDOWN_DEFENSE) tl.push_back("[Face-down Set monster] in " + zn);
                else if (defSlot->getPosition() == BattlePosition::FACEUP_DEFENSE)
                    tl.push_back(defSlot->getCard()->getName() + " (DEF " + std::to_string(defSlot->getCard()->getDef()) + ") in " + zn);
                else tl.push_back(defSlot->getCard()->getName() + " (ATK " + std::to_string(defSlot->getCard()->getAtk()) + ") in " + zn);
            }
            int tChoice = pickFrom(currentPlayerIdx, "Select the target monster to attack:", tl, "Cancel");
            if (tChoice < 0) {
                notify("Attack cancelled.");
                continue;
            }
            performAttack(attackerLoc, false, validTargets[tChoice]);
        }
    }
}

// Attack declaration -> response window (Mirror Force, Kuriboh...) -> damage calculation -> after-battle events
void GameManager::performAttack(ZoneLocation attackerLoc, bool direct, ZoneLocation targetLoc) {
    std::array<Player*, 2> players = {&player1, &player2};
    MonsterSlot* aSlot = field.getMonsterSlot(attackerLoc);
    if (!aSlot || aSlot->isEmpty()) return;
    std::shared_ptr<Card> attacker = aSlot->getCard();
    std::shared_ptr<Card> target;
    bool targetWasFaceDown = false;
    if (!direct) {
        MonsterSlot* tSlot = field.getMonsterSlot(targetLoc);
        if (!tSlot || tSlot->isEmpty()) return;
        target = tSlot->getCard();
        targetWasFaceDown = tSlot->getPosition() == BattlePosition::FACEDOWN_DEFENSE;
    }

    addLog(attacker->getName() + " declares an attack" + (direct ? " directly!" : " on " + (targetWasFaceDown ? std::string("a face-down monster") : target->getName()) + "!"));

    GameEvent ev;
    ev.type = EventType::ATTACK_DECLARED;
    ev.playerIdx = currentPlayerIdx;
    ev.card = attacker;
    ev.target = target;
    processEvent(ev);
    if (!running) return;

    // Is the attack still happening? (negated, attacker or target removed)
    auto zoneOf = [](const std::shared_ptr<Card>& c, ZoneLocation& out) {
        CardLocation l = c->getLocation();
        if (l.type == LocationType::MAIN_MONSTER_ZONE) { out = {ZoneType::MAIN_MONSTER, l.playerIdx, l.zoneIdx}; return true; }
        if (l.type == LocationType::EXTRA_MONSTER_ZONE) { out = {ZoneType::EXTRA_MONSTER, l.playerIdx, l.zoneIdx}; return true; }
        return false;
    };
    ZoneLocation aLoc = attackerLoc, tLoc = targetLoc;
    if (!zoneOf(attacker, aLoc)) { addLog("The attacking monster is gone: the attack does not continue."); return; }
    if (ev.negated) {
        addLog("The attack was negated!");
        field.getMonsterSlot(aLoc)->setAttacked(true);
        return;
    }
    if (!direct && (!zoneOf(target, tLoc) || target->getLocation().playerIdx != getOpponentPlayerIdx())) {
        addLog("The attack target is gone: the attack does not continue.");
        field.getMonsterSlot(aLoc)->setAttacked(true);
        return;
    }
    if (direct && !BattleEngine::canDirectAttack(field, getOpponentPlayerIdx())) {
        addLog("The opponent now controls a monster: the direct attack cannot continue.");
        field.getMonsterSlot(aLoc)->setAttacked(true);
        return;
    }

    int lpBefore[2] = {player1.getLP(), player2.getLP()};
    auto res = BattleEngine::executeAttack(players, field, currentPlayerIdx, aLoc, tLoc, direct);
    std::string message = res.message;
    if (ev.protectedPlayer >= 0 && players[ev.protectedPlayer]->getLP() < lpBefore[ev.protectedPlayer]) {
        players[ev.protectedPlayer]->modifyLP(lpBefore[ev.protectedPlayer] - players[ev.protectedPlayer]->getLP());
        message += " (Battle damage to " + players[ev.protectedPlayer]->getName() + " was reduced to 0.)";
    }
    notify(message);
    if (!res.success) return;
    checkGameEnd();
    if (!running) return;

    // After-battle events: flip effects and monsters destroyed by this battle
    if (targetWasFaceDown && target && Ops_onField(target)) {
        GameEvent flipped;
        flipped.type = EventType::FLIPPED;
        flipped.playerIdx = target->getController();
        flipped.card = target;
        processEvent(flipped);
    }
    for (const auto& c : {attacker, target}) {
        if (c && c->getLocation().type == LocationType::GRAVEYARD) {
            GameEvent sent;
            sent.type = EventType::SENT_TO_GY;
            sent.playerIdx = c->getOwner();
            sent.card = c;
            sent.from = CardLocation(LocationType::MAIN_MONSTER_ZONE, c->getOwner());
            sent.byBattle = true;
            processEvent(sent);
        }
    }
}

void GameManager::promptActivateEffect() {
    auto options = collectActivatable(currentPlayerIdx, nullptr, false);
    if (options.empty()) {
        notify("No cards or effects can be activated right now.");
        return;
    }
    std::vector<std::string> labels;
    for (const auto& o : options) labels.push_back("[" + o.where + "] " + o.card->getName() + " -> " + o.effect->getDescription());
    int choice = pickFrom(currentPlayerIdx, "Activate which card / effect?", labels, "Cancel");
    if (choice < 0) {
        notify("Cancelled.");
        return;
    }

    if (!activateEffect(currentPlayerIdx, options[choice], nullptr)) {
        notify("Activation cancelled.");
        return;
    }
    runChainBuilding(1 - currentPlayerIdx, nullptr);   // the opponent may respond first, then the chain resolves
}

void GameManager::promptSetSpellTrap() {
    Player& current = getCurrentPlayer();
    std::array<Player*, 2> players = {&player1, &player2};
    std::vector<std::shared_ptr<Card>> cards;
    for (const auto& c : current.getHand()) if (c->getType() != CardType::MONSTER) cards.push_back(c);
    if (cards.empty()) {
        notify("You have no Spell/Trap Cards in your hand.");
        return;
    }
    std::vector<int> freeZones;
    for (int i = 0; i < 5; ++i) if (field.isSTZEmpty(currentPlayerIdx, i)) freeZones.push_back(i);
    if (freeZones.empty()) {
        notify("[ERROR] You have no free Spell/Trap Zone.");
        return;
    }

    std::vector<std::string> labels;
    for (const auto& c : cards) labels.push_back(c->getName() + (c->getType() == CardType::TRAP ? " [Trap]" : " [Spell]"));
    int choice = pickFrom(currentPlayerIdx, "Select a Spell / Trap card to Set:", labels, "Cancel");
    if (choice < 0) {
        notify("Cancelled.");
        return;
    }
    auto card = cards[choice];
    int zone = freeZones[0];
    if (freeZones.size() > 1) {
        std::vector<std::string> opts;
        for (int z : freeZones) opts.push_back("Spell & Trap Zone " + std::to_string(z + 1));
        int zi = choose(currentPlayerIdx, "Set \"" + card->getName() + "\" in which zone? (1 = leftmost on your side)", opts, true);
        if (zi < 0) { notify("Cancelled."); return; }
        zone = freeZones[zi];
    }
    auto r = CardMovementManager::moveCard(players, field, card, CardLocation(LocationType::SPELL_TRAP_ZONE, currentPlayerIdx, zone),
                                           DeckPlacement::SHUFFLE, BattlePosition::FACEUP_ATTACK, /*isSet=*/true, turnCount);
    if (!r.success) {
        notify("[ERROR] " + r.message);
        return;
    }
    card->setTurnPlaced(turnCount);
    notify("Set a card in Spell & Trap Zone " + std::to_string(zone + 1) + ".");
}

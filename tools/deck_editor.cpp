// Deck editor for Player 1 / Player 2 - a native Windows (Win32) program: combo boxes, edit boxes, list views.
// Reads data/cards.json through the game's own CardDatabase and writes data/decks/player1.json / player2.json,
// which the game loads at startup.
//
// Build (see build.bat):  g++ -std=c++17 -Iinclude src/*.cpp tools/deck_editor.cpp -mwindows -lcomctl32 -o out/deck_editor.exe
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <commctrl.h>
#include <algorithm>
#include <cwchar>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "CardDatabase.h"
#include "Json.h"

namespace {

// ---------------------------------------------------------------- helpers
std::wstring W(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &w[0], n);
    return w;
}
std::string U8(const std::wstring& w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}
std::string lower(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}
std::string jsonEscape(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
                else o += static_cast<char>(c);
        }
    }
    return o;
}

bool isExtraCard(const CardData& c) {
    const std::string& f = c.frameType;
    return f.find("fusion") != std::string::npos || f.find("synchro") != std::string::npos ||
           f.find("xyz") != std::string::npos || f.find("link") != std::string::npos;
}

std::wstring levelText(const CardData& c) {
    if (!c.isMonster()) return L"";
    if (c.frameType == "link") return L"LINK-" + std::to_wstring(c.linkval);
    if (c.frameType.find("xyz") != std::string::npos) return L"Rank " + std::to_wstring(c.level);
    return L"Lv " + std::to_wstring(c.level);
}
std::wstring atkText(const CardData& c) { return c.isMonster() ? std::to_wstring(c.atk) : L""; }
std::wstring defText(const CardData& c) {
    if (!c.isMonster() || c.frameType == "link") return L"";
    return std::to_wstring(c.def);
}

// ---------------------------------------------------------------- state
enum Id {
    ID_SEARCH = 100, ID_TEXTCHK, ID_TYPE, ID_SORT, ID_POOL, ID_ADD,
    ID_PLAYER, ID_DECKNAME, ID_SAVE, ID_RELOAD, ID_MAIN, ID_EXTRA, ID_PLUS, ID_MINUS, ID_REMOVEALL, ID_CLEAR,
    ID_DETAILS, ID_STATUS, ID_POOLCOUNT, ID_MAINLBL, ID_EXTRALBL
};

struct Entry { int id; int count; };

// [Design pattern] Singleton-style application state (one global `app`) shared by the window procedure: it holds the Model
// (card database, the two decks) and the window handles (View); wndProc() acts as the Controller.
struct App {
    CardDatabase db;
    std::vector<const CardData*> pool;      // filtered + sorted card list on the left
    std::vector<Entry> mainDeck, extraDeck;
    int player = 0;                          // 0 = Player 1, 1 = Player 2
    bool dirty = false;
    HWND wnd = nullptr, search, textChk, type, sort, poolList, add, playerBox, deckName, save, reload;
    HWND mainList, extraList, plus, minus, removeAll, clear, details, status, poolCount, mainLbl, extraLbl;
    HWND lastDeckList = nullptr;
    HFONT font = nullptr;
} app;

const wchar_t* TYPE_FILTERS[] = {L"All cards", L"Monsters", L"Normal", L"Effect", L"Ritual", L"Fusion", L"Synchro", L"Xyz",
                                 L"Pendulum", L"Link", L"Spells", L"Traps"};
const wchar_t* SORTS[] = {L"Popularity", L"Name (A-Z)", L"ATK (high-low)", L"Level (high-low)"};

std::string deckPath(int player, bool forWriting) {
    std::string rel = std::string("decks/player") + (player == 0 ? "1" : "2") + ".json";
    std::string p = CardDatabase::findDataFile(rel);
    if (!forWriting) return p;
    std::ifstream probe(p);
    if (probe) return p;
    // not existing yet: put it next to cards.json
    std::string cards = CardDatabase::findDataFile("cards.json");
    size_t slash = cards.find_last_of("/\\");
    std::string dir = slash == std::string::npos ? std::string(".") : cards.substr(0, slash);
    CreateDirectoryW(W(dir + "/decks").c_str(), nullptr);
    return dir + "/" + rel;
}

std::vector<Entry>& deckFor(const CardData& c) { return isExtraCard(c) ? app.extraDeck : app.mainDeck; }

int copiesInDecks(int id) {
    int n = 0;
    for (const auto& e : app.mainDeck) if (e.id == id) n += e.count;
    for (const auto& e : app.extraDeck) if (e.id == id) n += e.count;
    return n;
}
int total(const std::vector<Entry>& d) { int n = 0; for (const auto& e : d) n += e.count; return n; }

void setStatus(const std::wstring& text) { SetWindowTextW(app.status, text.c_str()); }

void updateTitle() {
    std::wstring t = L"Yu-Gi-Oh! OCG - Deck Editor  (Player " + std::to_wstring(app.player + 1) + L")";
    if (app.dirty) t += L" *";
    SetWindowTextW(app.wnd, t.c_str());
}

// ---------------------------------------------------------------- deck lists
int kindOf(const CardData& c) { return c.isMonster() ? 0 : (c.type.find("Spell") != std::string::npos ? 1 : 2); }

void sortDeck(std::vector<Entry>& d) {
    std::stable_sort(d.begin(), d.end(), [](const Entry& a, const Entry& b) {
        const CardData* x = app.db.find(a.id);
        const CardData* y = app.db.find(b.id);
        if (!x || !y) return x != nullptr;
        if (kindOf(*x) != kindOf(*y)) return kindOf(*x) < kindOf(*y);
        return lower(x->name) < lower(y->name);
    });
}

void fillDeckList(HWND list, const std::vector<Entry>& deck) {
    int sel = ListView_GetNextItem(list, -1, LVNI_SELECTED);
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(list);
    int row = 0;
    for (const auto& e : deck) {
        const CardData* c = app.db.find(e.id);
        std::wstring name = c ? W(c->name) : L"(unknown id " + std::to_wstring(e.id) + L")";
        LVITEMW it = {};
        it.mask = LVIF_TEXT;
        it.iItem = row;
        it.pszText = const_cast<wchar_t*>(name.c_str());
        ListView_InsertItem(list, &it);
        std::wstring ty = c ? W(c->humanType) : L"";
        ListView_SetItemText(list, row, 1, const_cast<wchar_t*>(ty.c_str()));
        std::wstring cnt = L"x" + std::to_wstring(e.count);
        ListView_SetItemText(list, row, 2, const_cast<wchar_t*>(cnt.c_str()));
        ++row;
    }
    if (sel >= row) sel = row - 1;
    if (sel >= 0) ListView_SetItemState(list, sel, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, nullptr, TRUE);
}

void refreshDecks() {
    sortDeck(app.mainDeck);
    sortDeck(app.extraDeck);
    fillDeckList(app.mainList, app.mainDeck);
    fillDeckList(app.extraList, app.extraDeck);
    int m = total(app.mainDeck), e = total(app.extraDeck);
    SetWindowTextW(app.mainLbl, (L"Main Deck: " + std::to_wstring(m) + L" cards  (needs 40-60)").c_str());
    SetWindowTextW(app.extraLbl, (L"Extra Deck: " + std::to_wstring(e) + L" cards  (max 15)").c_str());
    updateTitle();
}

// ---------------------------------------------------------------- card pool
bool matchesType(const CardData& c, int filter) {
    const std::string& f = c.frameType;
    switch (filter) {
        case 0: return true;
        case 1: return c.isMonster();
        case 2: return f == "normal" || f == "normal_pendulum";
        case 3: return f == "effect" || f == "effect_pendulum";
        case 4: return f.find("ritual") != std::string::npos;
        case 5: return f.find("fusion") != std::string::npos;
        case 6: return f.find("synchro") != std::string::npos;
        case 7: return f.find("xyz") != std::string::npos;
        case 8: return f.find("pendulum") != std::string::npos;
        case 9: return f == "link";
        case 10: return c.type.find("Spell") != std::string::npos;
        case 11: return c.type.find("Trap") != std::string::npos;
    }
    return true;
}

void rebuildPool() {
    wchar_t buf[256];
    GetWindowTextW(app.search, buf, 256);
    std::string q = lower(U8(buf));
    bool inText = SendMessageW(app.textChk, BM_GETCHECK, 0, 0) == BST_CHECKED;
    int filter = static_cast<int>(SendMessageW(app.type, CB_GETCURSEL, 0, 0));
    int sort = static_cast<int>(SendMessageW(app.sort, CB_GETCURSEL, 0, 0));

    app.pool.clear();
    for (const auto& c : app.db.all()) {
        if (!matchesType(c, filter)) continue;
        if (!q.empty() && lower(c.name).find(q) == std::string::npos &&
            !(inText && lower(c.desc).find(q) != std::string::npos) &&
            lower(c.archetype).find(q) == std::string::npos) continue;
        app.pool.push_back(&c);
    }
    auto pop = [](const CardData* c) { return c->popularityRank > 0 ? c->popularityRank : 1 << 30; };
    std::stable_sort(app.pool.begin(), app.pool.end(), [&](const CardData* a, const CardData* b) {
        switch (sort) {
            case 1: return lower(a->name) < lower(b->name);
            case 2: return a->atk > b->atk;
            case 3: return a->level > b->level;
            default: return pop(a) < pop(b);
        }
    });
    ListView_SetItemCountEx(app.poolList, static_cast<int>(app.pool.size()), 0);
    InvalidateRect(app.poolList, nullptr, TRUE);
    SetWindowTextW(app.poolCount, (std::to_wstring(app.pool.size()) + L" cards").c_str());
}

std::wstring poolCell(int row, int col) {
    if (row < 0 || row >= static_cast<int>(app.pool.size())) return L"";
    const CardData& c = *app.pool[row];
    switch (col) {
        case 0: return W(c.name);
        case 1: return W(c.humanType);
        case 2: return levelText(c);
        case 3: return atkText(c);
        case 4: return defText(c);
        case 5: return W(c.attribute);
        case 6: return c.banlistOCG.empty() ? L"" : W(c.banlistOCG);
        case 7: { int n = copiesInDecks(c.id); return n ? L"x" + std::to_wstring(n) : L""; }
    }
    return L"";
}

// ---------------------------------------------------------------- details panel
void showDetails(const CardData* c) {
    if (!c) { SetWindowTextW(app.details, L""); return; }
    std::ostringstream o;
    o << c->name << "    (ID " << c->id << ")\r\n";
    o << c->humanType;
    if (!c->attribute.empty()) o << "  |  " << c->attribute;
    if (!c->race.empty()) o << "  |  " << c->race;
    o << "\r\n";
    if (c->isMonster()) {
        if (c->frameType == "link") {
            o << "LINK-" << c->linkval << "  ATK " << c->atk << "  Arrows:";
            for (const auto& m : c->linkMarkers) o << " " << m;
        } else {
            o << (c->frameType.find("xyz") != std::string::npos ? "Rank " : "Level ") << c->level
              << "  ATK " << c->atk << " / DEF " << c->def;
            if (c->frameType.find("pendulum") != std::string::npos) o << "  Scale " << c->scale;
        }
        o << "\r\n";
    }
    if (!c->archetype.empty()) o << "Archetype: " << c->archetype << "\r\n";
    if (!c->banlistOCG.empty()) o << "OCG banlist: " << c->banlistOCG << "\r\n";
    o << "\r\n";
    for (char ch : c->desc) { if (ch == '\n') o << "\r\n"; else if (ch != '\r') o << ch; }
    SetWindowTextW(app.details, W(o.str()).c_str());
}

const CardData* selectedIn(HWND list, const std::vector<Entry>* deck) {
    int i = ListView_GetNextItem(list, -1, LVNI_SELECTED);
    if (i < 0) return nullptr;
    if (!deck) return i < static_cast<int>(app.pool.size()) ? app.pool[i] : nullptr;
    return i < static_cast<int>(deck->size()) ? app.db.find((*deck)[i].id) : nullptr;
}

// ---------------------------------------------------------------- editing
void addCard(const CardData* c) {
    if (!c) return;
    auto& deck = deckFor(*c);
    bool extra = isExtraCard(*c);
    if (copiesInDecks(c->id) >= 3) { setStatus(L"A deck can hold at most 3 copies of \"" + W(c->name) + L"\"."); return; }
    if (extra && total(deck) >= 15) { setStatus(L"The Extra Deck is full (15 cards)."); return; }
    if (!extra && total(deck) >= 60) { setStatus(L"The Main Deck is full (60 cards)."); return; }
    auto it = std::find_if(deck.begin(), deck.end(), [&](const Entry& e) { return e.id == c->id; });
    if (it != deck.end()) ++it->count; else deck.push_back({c->id, 1});
    app.dirty = true;
    std::wstring msg = L"Added \"" + W(c->name) + L"\".";
    if (!c->banlistOCG.empty()) msg += L"  Note: " + W(c->banlistOCG) + L" on the OCG banlist.";
    setStatus(msg);
    refreshDecks();
    InvalidateRect(app.poolList, nullptr, FALSE);
}

void removeCard(std::vector<Entry>& deck, int row, bool all) {
    if (row < 0 || row >= static_cast<int>(deck.size())) return;
    if (all || --deck[row].count <= 0) deck.erase(deck.begin() + row);
    app.dirty = true;
    refreshDecks();
    InvalidateRect(app.poolList, nullptr, FALSE);
}

// The deck list the user last selected a card in. Clicking a button moves the keyboard focus away from the list, so the
// focus can't be used to tell which list is meant; only one of the two lists keeps a selection at a time.
struct Sel { std::vector<Entry>* deck; int row; };
Sel currentDeckSelection() {
    int m = ListView_GetNextItem(app.mainList, -1, LVNI_SELECTED);
    int e = ListView_GetNextItem(app.extraList, -1, LVNI_SELECTED);
    if (e >= 0 && (m < 0 || app.lastDeckList == app.extraList)) return {&app.extraDeck, e};
    if (m >= 0) return {&app.mainDeck, m};
    return {nullptr, -1};
}

bool loadDeck(int player) {
    app.mainDeck.clear();
    app.extraDeck.clear();
    std::ifstream f(deckPath(player, false), std::ios::binary);
    std::wstring name = L"Player " + std::to_wstring(player + 1) + L" deck";
    std::wstring problems;
    if (f) {
        std::stringstream ss;
        ss << f.rdbuf();
        try {
            Json j = Json::parse(ss.str());
            if (j["name"].isString()) name = W(j["name"].asString());
            auto read = [&](const Json& arr, std::vector<Entry>& out) {
                for (const auto& item : arr.items()) {
                    int count = 1;
                    const CardData* c = nullptr;
                    if (item.isNumber()) c = app.db.find(item.asInt());
                    else if (item.isObject()) {
                        count = item["count"].asInt(1);
                        if (item.has("id")) c = app.db.find(item["id"].asInt());
                        if (!c && item.has("name")) c = app.db.findByName(item["name"].asString());
                    }
                    if (!c) { problems += L" [unknown card skipped]"; continue; }
                    auto& dst = isExtraCard(*c) ? app.extraDeck : app.mainDeck;
                    (void)out;
                    auto it = std::find_if(dst.begin(), dst.end(), [&](const Entry& e) { return e.id == c->id; });
                    if (it != dst.end()) it->count = std::min(3, it->count + count); else dst.push_back({c->id, std::min(3, std::max(1, count))});
                }
            };
            read(j["main"], app.mainDeck);
            read(j["extra"], app.extraDeck);
        } catch (const std::exception& ex) {
            MessageBoxW(app.wnd, (L"Could not read the deck file:\n" + W(ex.what())).c_str(), L"Deck Editor", MB_ICONWARNING);
        }
    }
    SetWindowTextW(app.deckName, name.c_str());
    app.dirty = false;
    refreshDecks();
    InvalidateRect(app.poolList, nullptr, FALSE);
    setStatus(f ? L"Loaded the deck." + problems : L"No deck file yet - starting an empty deck.");
    return true;
}

bool saveDeck() {
    int m = total(app.mainDeck), e = total(app.extraDeck);
    if (m < 40 || m > 60) {
        std::wstring q = L"The Main Deck has " + std::to_wstring(m) + L" cards (a legal deck has 40-60).\nSave it anyway?";
        if (MessageBoxW(app.wnd, q.c_str(), L"Deck Editor", MB_YESNO | MB_ICONQUESTION) != IDYES) return false;
    }
    wchar_t nameBuf[256];
    GetWindowTextW(app.deckName, nameBuf, 256);
    std::ostringstream o;
    auto writeList = [&](const char* key, const std::vector<Entry>& d, bool last) {
        o << "  \"" << key << "\": [\n";
        for (size_t i = 0; i < d.size(); ++i) {
            const CardData* c = app.db.find(d[i].id);
            o << "    {\"id\": " << d[i].id << ", \"name\": \"" << jsonEscape(c ? c->name : "") << "\", \"count\": " << d[i].count << "}"
              << (i + 1 < d.size() ? "," : "") << "\n";
        }
        o << "  ]" << (last ? "" : ",") << "\n";
    };
    o << "{\n  \"name\": \"" << jsonEscape(U8(nameBuf)) << "\",\n";
    writeList("main", app.mainDeck, false);
    writeList("extra", app.extraDeck, true);
    o << "}\n";
    std::string path = deckPath(app.player, true);
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        MessageBoxW(app.wnd, (L"Could not write:\n" + W(path)).c_str(), L"Deck Editor", MB_ICONERROR);
        return false;
    }
    out << o.str();
    out.close();
    app.dirty = false;
    updateTitle();
    setStatus(L"Saved to " + W(path) + L"  (Main " + std::to_wstring(m) + L", Extra " + std::to_wstring(e) + L").");
    return true;
}

// Returns false if the user cancelled.
bool askSaveIfDirty() {
    if (!app.dirty) return true;
    int r = MessageBoxW(app.wnd, (L"Save the changes to Player " + std::to_wstring(app.player + 1) + L"'s deck?").c_str(),
                        L"Deck Editor", MB_YESNOCANCEL | MB_ICONQUESTION);
    if (r == IDCANCEL) return false;
    if (r == IDYES) return saveDeck();
    return true;
}

// ---------------------------------------------------------------- layout / creation
void addColumn(HWND list, int idx, const wchar_t* text, int width) {
    LVCOLUMNW col = {};
    col.mask = LVCF_TEXT | LVCF_WIDTH;
    col.pszText = const_cast<wchar_t*>(text);
    col.cx = width;
    ListView_InsertColumn(list, idx, &col);
}

HWND mk(const wchar_t* cls, const wchar_t* text, DWORD style, int id, DWORD ex = 0) {
    return CreateWindowExW(ex, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, app.wnd,
                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
}

void layout() {
    RECT rc;
    GetClientRect(app.wnd, &rc);
    int W_ = rc.right, H_ = rc.bottom;
    const int M = 8, detailsH = 150, statusH = 22;
    int leftW = (W_ - 3 * M) * 11 / 20;
    int rx = M + leftW + M, rw = W_ - rx - M;
    int bottomTop = H_ - M - detailsH;

    MoveWindow(GetDlgItem(app.wnd, 9001), M, 12, 52, 20, TRUE);
    MoveWindow(app.search, M + 54, 8, leftW - 54 - 190, 24, TRUE);
    MoveWindow(app.textChk, M + leftW - 184, 9, 184, 22, TRUE);
    MoveWindow(GetDlgItem(app.wnd, 9002), M, 44, 40, 20, TRUE);
    MoveWindow(app.type, M + 42, 40, 130, 300, TRUE);
    MoveWindow(GetDlgItem(app.wnd, 9003), M + 182, 44, 34, 20, TRUE);
    MoveWindow(app.sort, M + 218, 40, 150, 300, TRUE);
    MoveWindow(app.poolCount, M + leftW - 90, 44, 90, 20, TRUE);
    int poolBottom = bottomTop - statusH - 44 - 4;
    MoveWindow(app.poolList, M, 70, leftW, poolBottom - 70, TRUE);
    MoveWindow(app.add, M, poolBottom + 6, 220, 30, TRUE);

    MoveWindow(GetDlgItem(app.wnd, 9004), rx, 12, 50, 20, TRUE);
    MoveWindow(app.playerBox, rx + 52, 8, 110, 200, TRUE);
    MoveWindow(GetDlgItem(app.wnd, 9005), rx + 172, 12, 86, 20, TRUE);
    MoveWindow(app.deckName, rx + 260, 8, rw - 260 - 170, 24, TRUE);
    MoveWindow(app.save, rx + rw - 164, 7, 80, 26, TRUE);
    MoveWindow(app.reload, rx + rw - 80, 7, 80, 26, TRUE);

    MoveWindow(app.mainLbl, rx, 44, rw, 20, TRUE);
    int listsTop = 66, btnH = 30;
    int avail = bottomTop - statusH - listsTop - 26 - btnH - 16;
    int mainH = avail * 68 / 100, extraH = avail - mainH;
    MoveWindow(app.mainList, rx, listsTop, rw, mainH, TRUE);
    MoveWindow(app.extraLbl, rx, listsTop + mainH + 4, rw, 20, TRUE);
    MoveWindow(app.extraList, rx, listsTop + mainH + 26, rw, extraH, TRUE);
    int by = listsTop + mainH + 26 + extraH + 6;
    MoveWindow(app.plus, rx, by, 90, btnH, TRUE);
    MoveWindow(app.minus, rx + 96, by, 90, btnH, TRUE);
    MoveWindow(app.removeAll, rx + 192, by, 140, btnH, TRUE);
    MoveWindow(app.clear, rx + rw - 110, by, 110, btnH, TRUE);

    MoveWindow(app.status, M, bottomTop - statusH - 2, W_ - 2 * M, statusH, TRUE);
    MoveWindow(app.details, M, bottomTop, W_ - 2 * M, detailsH, TRUE);
}

void createControls() {
    mk(L"STATIC", L"Search:", 0, 9001);
    app.search = mk(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, ID_SEARCH, WS_EX_CLIENTEDGE);
    app.textChk = mk(L"BUTTON", L"Also search card text", WS_TABSTOP | BS_AUTOCHECKBOX, ID_TEXTCHK);
    mk(L"STATIC", L"Type:", 0, 9002);
    app.type = mk(L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, ID_TYPE);
    mk(L"STATIC", L"Sort:", 0, 9003);
    app.sort = mk(L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, ID_SORT);
    app.poolCount = mk(L"STATIC", L"", SS_RIGHT, ID_POOLCOUNT);
    app.poolList = mk(WC_LISTVIEWW, L"", WS_TABSTOP | LVS_REPORT | LVS_OWNERDATA | LVS_SINGLESEL | LVS_SHOWSELALWAYS, ID_POOL, WS_EX_CLIENTEDGE);
    app.add = mk(L"BUTTON", L"Add to deck  >>  (double-click)", WS_TABSTOP | BS_PUSHBUTTON, ID_ADD);

    mk(L"STATIC", L"Player:", 0, 9004);
    app.playerBox = mk(L"COMBOBOX", L"", WS_TABSTOP | CBS_DROPDOWNLIST, ID_PLAYER);
    mk(L"STATIC", L"Deck name:", 0, 9005);
    app.deckName = mk(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, ID_DECKNAME, WS_EX_CLIENTEDGE);
    app.save = mk(L"BUTTON", L"Save", WS_TABSTOP | BS_PUSHBUTTON, ID_SAVE);
    app.reload = mk(L"BUTTON", L"Reload", WS_TABSTOP | BS_PUSHBUTTON, ID_RELOAD);
    app.mainLbl = mk(L"STATIC", L"Main Deck", 0, ID_MAINLBL);
    app.mainList = mk(WC_LISTVIEWW, L"", WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS, ID_MAIN, WS_EX_CLIENTEDGE);
    app.extraLbl = mk(L"STATIC", L"Extra Deck", 0, ID_EXTRALBL);
    app.extraList = mk(WC_LISTVIEWW, L"", WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS, ID_EXTRA, WS_EX_CLIENTEDGE);
    app.plus = mk(L"BUTTON", L"+1 copy", WS_TABSTOP | BS_PUSHBUTTON, ID_PLUS);
    app.minus = mk(L"BUTTON", L"-1 copy", WS_TABSTOP | BS_PUSHBUTTON, ID_MINUS);
    app.removeAll = mk(L"BUTTON", L"Remove all copies", WS_TABSTOP | BS_PUSHBUTTON, ID_REMOVEALL);
    app.clear = mk(L"BUTTON", L"Clear deck", WS_TABSTOP | BS_PUSHBUTTON, ID_CLEAR);
    app.status = mk(L"STATIC", L"", SS_SUNKEN | SS_CENTERIMAGE, ID_STATUS);
    app.details = mk(L"EDIT", L"", WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, ID_DETAILS, WS_EX_CLIENTEDGE);

    for (auto t : TYPE_FILTERS) SendMessageW(app.type, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(t));
    SendMessageW(app.type, CB_SETCURSEL, 0, 0);
    for (auto t : SORTS) SendMessageW(app.sort, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(t));
    SendMessageW(app.sort, CB_SETCURSEL, 0, 0);
    SendMessageW(app.playerBox, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Player 1"));
    SendMessageW(app.playerBox, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Player 2"));
    SendMessageW(app.playerBox, CB_SETCURSEL, 0, 0);

    for (HWND l : {app.poolList, app.mainList, app.extraList})
        ListView_SetExtendedListViewStyle(l, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);
    addColumn(app.poolList, 0, L"Name", 230);
    addColumn(app.poolList, 1, L"Type", 120);
    addColumn(app.poolList, 2, L"Level", 60);
    addColumn(app.poolList, 3, L"ATK", 50);
    addColumn(app.poolList, 4, L"DEF", 50);
    addColumn(app.poolList, 5, L"Attr.", 55);
    addColumn(app.poolList, 6, L"OCG list", 85);
    addColumn(app.poolList, 7, L"In deck", 55);
    for (HWND l : {app.mainList, app.extraList}) {
        addColumn(l, 0, L"Name", 250);
        addColumn(l, 1, L"Type", 140);
        addColumn(l, 2, L"Copies", 60);
    }

    app.font = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    EnumChildWindows(app.wnd, [](HWND h, LPARAM f) -> BOOL { SendMessageW(h, WM_SETFONT, f, TRUE); return TRUE; },
                     reinterpret_cast<LPARAM>(app.font));
}

LRESULT CALLBACK wndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SIZE:
            if (app.status) layout();
            return 0;
        case WM_GETMINMAXINFO: {
            auto* mm = reinterpret_cast<MINMAXINFO*>(lp);
            mm->ptMinTrackSize.x = 980;
            mm->ptMinTrackSize.y = 620;
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp), code = HIWORD(wp);
            switch (id) {
                case ID_SEARCH: if (code == EN_CHANGE) rebuildPool(); break;
                case ID_TEXTCHK: rebuildPool(); break;
                case ID_TYPE: case ID_SORT: if (code == CBN_SELCHANGE) rebuildPool(); break;
                case ID_ADD: addCard(selectedIn(app.poolList, nullptr)); break;
                case ID_PLUS: { Sel s = currentDeckSelection(); if (s.deck) addCard(app.db.find((*s.deck)[s.row].id)); break; }
                case ID_MINUS: { Sel s = currentDeckSelection(); if (s.deck) removeCard(*s.deck, s.row, false); break; }
                case ID_REMOVEALL: { Sel s = currentDeckSelection(); if (s.deck) removeCard(*s.deck, s.row, true); break; }
                case ID_CLEAR:
                    if (MessageBoxW(h, L"Remove every card from this deck?", L"Deck Editor", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                        app.mainDeck.clear(); app.extraDeck.clear(); app.dirty = true; refreshDecks();
                        InvalidateRect(app.poolList, nullptr, FALSE);
                    }
                    break;
                case ID_DECKNAME: if (code == EN_CHANGE && GetFocus() == app.deckName) { app.dirty = true; updateTitle(); } break;
                case ID_SAVE: saveDeck(); break;
                case ID_RELOAD:
                    if (!app.dirty || MessageBoxW(h, L"Discard your changes and reload the saved deck?", L"Deck Editor", MB_YESNO | MB_ICONQUESTION) == IDYES)
                        loadDeck(app.player);
                    break;
                case ID_PLAYER:
                    if (code == CBN_SELCHANGE) {
                        int np = static_cast<int>(SendMessageW(app.playerBox, CB_GETCURSEL, 0, 0));
                        if (np == app.player) break;
                        if (!askSaveIfDirty()) { SendMessageW(app.playerBox, CB_SETCURSEL, app.player, 0); break; }
                        app.player = np;
                        loadDeck(app.player);
                    }
                    break;
            }
            return 0;
        }
        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lp);
            if (nm->idFrom == ID_POOL) {
                if (nm->code == LVN_GETDISPINFOW) {
                    auto* di = reinterpret_cast<NMLVDISPINFOW*>(lp);
                    if (di->item.mask & LVIF_TEXT) {
                        std::wstring t = poolCell(di->item.iItem, di->item.iSubItem);
                        wcsncpy(di->item.pszText, t.c_str(), di->item.cchTextMax - 1);
                        di->item.pszText[di->item.cchTextMax - 1] = 0;
                    }
                } else if (nm->code == LVN_ITEMCHANGED) {
                    auto* n = reinterpret_cast<NMLISTVIEW*>(lp);
                    if ((n->uNewState & LVIS_SELECTED)) showDetails(selectedIn(app.poolList, nullptr));
                } else if (nm->code == NM_DBLCLK) {
                    addCard(selectedIn(app.poolList, nullptr));
                }
            } else if (nm->idFrom == ID_MAIN || nm->idFrom == ID_EXTRA) {
                bool isMain = nm->idFrom == ID_MAIN;
                HWND list = isMain ? app.mainList : app.extraList;
                auto& deck = isMain ? app.mainDeck : app.extraDeck;
                HWND other = isMain ? app.extraList : app.mainList;
                if (nm->code == LVN_ITEMCHANGED) {
                    auto* n = reinterpret_cast<NMLISTVIEW*>(lp);
                    if (n->uNewState & LVIS_SELECTED) {
                        app.lastDeckList = list;
                        ListView_SetItemState(other, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);   // one selection across both lists
                        showDetails(selectedIn(list, &deck));
                    }
                } else if (nm->code == NM_CLICK || nm->code == NM_SETFOCUS) {
                    app.lastDeckList = list;
                } else if (nm->code == NM_DBLCLK) {
                    removeCard(deck, ListView_GetNextItem(list, -1, LVNI_SELECTED), false);
                }
            }
            return 0;
        }
        case WM_CLOSE:
            if (!askSaveIfDirty()) return 0;
            DestroyWindow(h);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

} // namespace

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int show) {
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    std::string err;
    std::string cardsPath = CardDatabase::findDataFile("cards.json");
    if (!app.db.load(cardsPath, err)) {
        MessageBoxW(nullptr, (L"Could not load data/cards.json:\n" + W(err)).c_str(), L"Deck Editor", MB_ICONERROR);
        return 1;
    }

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"YgoDeckEditor";
    RegisterClassExW(&wc);

    app.wnd = CreateWindowExW(0, wc.lpszClassName, L"Yu-Gi-Oh! OCG - Deck Editor", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                              CW_USEDEFAULT, CW_USEDEFAULT, 1280, 780, nullptr, nullptr, inst, nullptr);
    createControls();
    layout();
    rebuildPool();
    loadDeck(0);
    ShowWindow(app.wnd, show);

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(app.wnd, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    return static_cast<int>(m.wParam);
}

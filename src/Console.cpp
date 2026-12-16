#include "Console.h"
#include <iostream>
#include <cstdlib>

namespace Console {
void present(const std::vector<std::string>& lines) {
    std::string frame = "\033[H";
    for (const auto& l : lines) frame += l + "\033[K\n";
    frame += "\033[J";
    std::cout << frame << std::flush;
}

std::string fit(const std::string& s, size_t width, bool pad) {
    std::string out;
    size_t chars = 0;
    for (size_t i = 0; i < s.size() && chars < width;) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 1;
        if (i + len > s.size()) len = 1;
        out.append(s, i, len);
        i += len;
        ++chars;
    }
    if (pad) out.append(width - chars, ' ');
    return out;
}
}

#ifdef _WIN32
#include <windows.h>
#include <conio.h>

#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif

namespace {
bool isRealConsole() {
    DWORD mode = 0;
    return GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode) != 0;
}
bool g_vt = false;   // ANSI escapes enabled on stdout
}

// Test hook: YGO_TEST_KEYS="UDLR<enter=E><esc=X><tab=T>, other chars are literal keys" feeds scripted key presses
// (and turns the arrow UI on even when output is piped). When the script runs out, readKey reports Eof.
namespace {
size_t g_scriptPos = 0;
const char* scriptKeys() { return std::getenv("YGO_TEST_KEYS"); }
}

bool Console::interactive() {
    if (scriptKeys()) return true;
    DWORD mode = 0;
    return g_vt && GetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), &mode) != 0;
}

Console::KeyPress Console::readKey() {
    if (const char* sk = scriptKeys()) {
        if (g_scriptPos >= std::string(sk).size()) return {Key::Eof, 0};
        switch (sk[g_scriptPos++]) {
            case 'U': return {Key::Up, 0};
            case 'D': return {Key::Down, 0};
            case 'L': return {Key::Left, 0};
            case 'R': return {Key::Right, 0};
            case 'E': return {Key::Enter, 0};
            case 'X': return {Key::Esc, 0};
            case 'T': return {Key::Tab, 0};
            default:  return {Key::Char, sk[g_scriptPos - 1]};
        }
    }
    int c = _getch();
    if (c == 0 || c == 0xE0) {
        switch (_getch()) {
            case 72: return {Key::Up, 0};
            case 80: return {Key::Down, 0};
            case 75: return {Key::Left, 0};
            case 77: return {Key::Right, 0};
            case 73: return {Key::PageUp, 0};
            case 81: return {Key::PageDown, 0};
            case 71: return {Key::Home, 0};
            case 79: return {Key::End, 0};
            default: return {Key::Char, 0};
        }
    }
    switch (c) {
        case 3:  return {Key::Eof, 0};
        case 13: return {Key::Enter, 0};
        case 27: return {Key::Esc, 0};
        case 9:  return {Key::Tab, 0};
        case 8:  return {Key::Backspace, 0};
        default: return {Key::Char, static_cast<char>(c)};
    }
}

void Console::sleepMs(int ms) { if (!scriptKeys()) Sleep(static_cast<DWORD>(ms)); }

void Console::hideCursor(bool hide) {
    if (g_vt || scriptKeys()) std::cout << (hide ? "\033[?25l" : "\033[?25h") << std::flush;
}

void Console::init(int cols, int rows, const std::string& title) {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    if (!isRealConsole()) return;
    {   // ANSI escape support (colours, in-place redraw) - Windows 10+
        HANDLE ho = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD om = 0;
        if (GetConsoleMode(ho, &om)) g_vt = SetConsoleMode(ho, om | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
    }

    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    SetConsoleTitleA(title.c_str());

    COORD largest = GetLargestConsoleWindowSize(h);
    if (largest.X > 0 && cols > largest.X) cols = largest.X;
    if (largest.Y > 0 && rows > largest.Y) rows = largest.Y;

    // Order matters: shrink the window, resize the buffer, then grow the window to match.
    SMALL_RECT tiny = {0, 0, 1, 1};
    SetConsoleWindowInfo(h, TRUE, &tiny);
    COORD size = {static_cast<SHORT>(cols), static_cast<SHORT>(rows)};
    SetConsoleScreenBufferSize(h, size);
    SMALL_RECT win = {0, 0, static_cast<SHORT>(cols - 1), static_cast<SHORT>(rows - 1)};
    SetConsoleWindowInfo(h, TRUE, &win);

    // Lock the size: no drag-resize, no maximize button.
    if (HWND hwnd = GetConsoleWindow()) {
        LONG style = GetWindowLongA(hwnd, GWL_STYLE);
        style &= ~(WS_SIZEBOX | WS_MAXIMIZEBOX);
        SetWindowLongA(hwnd, GWL_STYLE, style);
    }
}

void Console::clear() {
    std::cout.flush();
    if (!isRealConsole()) {
        std::cout << "\n----------------------------------------\n";
        return;
    }
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(h, &info)) return;
    DWORD cells = static_cast<DWORD>(info.dwSize.X) * static_cast<DWORD>(info.dwSize.Y);
    DWORD written = 0;
    COORD home = {0, 0};
    FillConsoleOutputCharacterA(h, ' ', cells, home, &written);
    FillConsoleOutputAttribute(h, info.wAttributes, cells, home, &written);
    SetConsoleCursorPosition(h, home);
}

#else
bool Console::interactive() { return false; }
Console::KeyPress Console::readKey() { return {Key::Eof, 0}; }
void Console::hideCursor(bool) {}
void Console::sleepMs(int) {}
void Console::init(int, int, const std::string&) {}
void Console::clear() { std::cout << "\033[2J\033[3J\033[H" << std::flush; }
#endif

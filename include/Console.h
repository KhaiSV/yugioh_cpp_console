#pragma once
#include <string>
#include <vector>

// Small console helper (Windows console / Windows Terminal, with an ANSI fallback elsewhere).
// [Design pattern] Facade + Adapter: hides the Win32 console API (and the non-Windows fallback chosen with #ifdef in
// Console.cpp) behind a few portable functions (clear, readKey, present, fit...). The rest of the game never includes
// windows.h.
namespace Console {
    // Fixes the console to cols x rows characters and disables resizing/maximizing (Windows conhost).
    // Windows Terminal ignores programmatic resizing; the rest of the game works the same there.
    void init(int cols, int rows, const std::string& title);
    // Wipes the whole screen and puts the cursor at the top-left. Does nothing harmful when output is piped.
    void clear();

    // ---- keyboard navigation (arrow keys) ----
    enum class Key { Up, Down, Left, Right, PageUp, PageDown, Home, End, Enter, Esc, Tab, Backspace, Char, Eof };
    struct KeyPress { Key key; char ch; };
    // True when stdin and stdout are a real console that understands ANSI escapes => arrow-key UI can be used.
    // False when input/output is piped (tests, scripted runs): the game then falls back to typed numbers.
    bool interactive();
    // Blocks until a key is pressed. Ctrl+C is reported as Key::Eof.
    KeyPress readKey();
    void hideCursor(bool hide);
    // Short pause so the player can see an animation-less change (e.g. a card placed on the field before it resolves).
    void sleepMs(int ms);
    // Paints a whole screen in one write: cursor home, every line cleared to its end, everything below erased. No flicker.
    void present(const std::vector<std::string>& lines);

    // UTF-8 aware: cuts to at most `width` characters (code points) and optionally pads with spaces to exactly `width`.
    std::string fit(const std::string& s, size_t width, bool pad = true);
}

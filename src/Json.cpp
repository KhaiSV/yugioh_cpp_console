#include "Json.h"
#include <cstdlib>

namespace {
const Json kNull;
}

const Json& Json::operator[](size_t i) const {
    return (t == Type::Array && i < arr.size()) ? arr[i] : kNull;
}

const Json& Json::operator[](const std::string& key) const {
    if (t == Type::Object) {
        for (const auto& kv : obj) if (kv.first == key) return kv.second;
    }
    return kNull;
}

bool Json::has(const std::string& key) const {
    if (t != Type::Object) return false;
    for (const auto& kv : obj) if (kv.first == key) return true;
    return false;
}

// [Design pattern] Recursive-descent parser (Interpreter-style): one method per grammar rule (value, object, array...).
class JsonParser {
    const std::string& s;
    size_t p = 0;

    [[noreturn]] void fail(const std::string& msg) const {
        int line = 1;
        for (size_t i = 0; i < p && i < s.size(); ++i) if (s[i] == '\n') ++line;
        throw std::runtime_error("JSON error at line " + std::to_string(line) + ": " + msg);
    }
    void ws() { while (p < s.size() && (s[p] == ' ' || s[p] == '\t' || s[p] == '\n' || s[p] == '\r')) ++p; }
    bool eat(char c) { ws(); if (p < s.size() && s[p] == c) { ++p; return true; } return false; }

    static void appendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) out += static_cast<char>(cp);
        else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { out += static_cast<char>(0xE0 | (cp >> 12)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
        else { out += static_cast<char>(0xF0 | (cp >> 18)); out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
    }
    unsigned hex4() {
        if (p + 4 > s.size()) fail("bad \\u escape");
        unsigned v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = s[p++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= c - '0';
            else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
            else fail("bad hex digit");
        }
        return v;
    }
    std::string parseString() {
        ++p; // opening quote
        std::string out;
        while (true) {
            if (p >= s.size()) fail("unterminated string");
            char c = s[p++];
            if (c == '"') break;
            if (c != '\\') { out += c; continue; }
            if (p >= s.size()) fail("bad escape");
            char e = s[p++];
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    unsigned cp = hex4();
                    if (cp >= 0xD800 && cp < 0xDC00 && p + 1 < s.size() && s[p] == '\\' && s[p + 1] == 'u') {
                        p += 2;
                        unsigned lo = hex4();
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: fail("unknown escape");
            }
        }
        return out;
    }

public:
    explicit JsonParser(const std::string& text) : s(text) {}

    Json value(int depth = 0) {
        if (depth > 64) fail("nesting too deep");
        ws();
        if (p >= s.size()) fail("unexpected end of input");
        Json j;
        char c = s[p];
        if (c == '{') {
            ++p; j.t = Json::Type::Object;
            if (eat('}')) return j;
            do {
                ws();
                if (p >= s.size() || s[p] != '"') fail("expected string key");
                std::string key = parseString();
                if (!eat(':')) fail("expected ':'");
                j.obj.emplace_back(std::move(key), value(depth + 1));
            } while (eat(','));
            if (!eat('}')) fail("expected '}'");
        } else if (c == '[') {
            ++p; j.t = Json::Type::Array;
            if (eat(']')) return j;
            do { j.arr.push_back(value(depth + 1)); } while (eat(','));
            if (!eat(']')) fail("expected ']'");
        } else if (c == '"') {
            j.t = Json::Type::String; j.str = parseString();
        } else if (s.compare(p, 4, "true") == 0) { p += 4; j.t = Json::Type::Bool; j.b = true; }
        else if (s.compare(p, 5, "false") == 0) { p += 5; j.t = Json::Type::Bool; j.b = false; }
        else if (s.compare(p, 4, "null") == 0) { p += 4; }
        else {
            char* end = nullptr;
            double v = std::strtod(s.c_str() + p, &end);
            if (end == s.c_str() + p) fail(std::string("unexpected character '") + c + "'");
            p = static_cast<size_t>(end - s.c_str());
            j.t = Json::Type::Number; j.num = v;
        }
        return j;
    }

    void finish() { ws(); if (p != s.size()) fail("trailing characters"); }
};

Json Json::parse(const std::string& text) {
    JsonParser parser(text);
    Json j = parser.value();
    parser.finish();
    return j;
}

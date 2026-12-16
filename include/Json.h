#pragma once
#include <string>
#include <vector>
#include <utility>
#include <stdexcept>

// Minimal dependency-free JSON value + parser (enough for the card / deck files).
// [Design pattern] Composite: a Json value is either a leaf (null/bool/number/string) or a container of other Json values
// (array/object), and all of them are treated through the same type.
class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Json() = default;

    static Json parse(const std::string& text);          // throws std::runtime_error with line info

    Type type() const { return t; }
    bool isNull() const { return t == Type::Null; }
    bool isArray() const { return t == Type::Array; }
    bool isObject() const { return t == Type::Object; }
    bool isString() const { return t == Type::String; }
    bool isNumber() const { return t == Type::Number; }

    std::string asString(const std::string& def = "") const { return t == Type::String ? str : def; }
    int asInt(int def = 0) const { return t == Type::Number ? static_cast<int>(num) : def; }
    double asDouble(double def = 0) const { return t == Type::Number ? num : def; }
    bool asBool(bool def = false) const { return t == Type::Bool ? b : def; }

    size_t size() const { return t == Type::Array ? arr.size() : (t == Type::Object ? obj.size() : 0); }
    const Json& operator[](size_t i) const;               // Null if out of range
    const Json& operator[](const std::string& key) const; // Null if missing
    bool has(const std::string& key) const;
    const std::vector<Json>& items() const { return arr; }
    const std::vector<std::pair<std::string, Json>>& members() const { return obj; }

private:
    friend class JsonParser;
    Type t = Type::Null;
    bool b = false;
    double num = 0;
    std::string str;
    std::vector<Json> arr;
    std::vector<std::pair<std::string, Json>> obj;
};

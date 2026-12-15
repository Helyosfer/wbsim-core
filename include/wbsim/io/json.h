// SPDX-License-Identifier: MIT
// wbsim/io/json.h — Minimal JSON reader and writer (RFC 8259), header-only, no dependencies.
// Part of wbsim-core. Used for scenario files (wbsim/io/scenario.h); usable on its own.
//
//   wb::json::Value v; wb::json::Error e;
//   if (!wb::json::Parse(text, v, e)) printf("%d:%d: %s\n", e.line, e.column, e.message.c_str());
//   double v0 = v["projectile"]["v"].AsNumber(360.0);
//   std::string out = wb::json::Dump(v, 2);
//
// Objects keep member order. Numbers are doubles, parsed and printed in the "C" locale (the program's default
// unless it calls setlocale). Nesting deeper than kMaxDepth is rejected instead of overflowing the stack.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace wb {
namespace json {

enum class Type { Null, Bool, Number, String, Array, Object };

class Value {
public:
    Value() = default;
    Value(std::nullptr_t) {}
    Value(bool b) : type_(Type::Bool), bool_(b) {}
    Value(double d) : type_(Type::Number), num_(d) {}
    Value(int i) : type_(Type::Number), num_(i) {}
    Value(const char* s) : type_(Type::String), str_(s) {}
    Value(std::string s) : type_(Type::String), str_(std::move(s)) {}

    static Value Array() {
        Value v;
        v.type_ = Type::Array;
        return v;
    }
    static Value Object() {
        Value v;
        v.type_ = Type::Object;
        return v;
    }

    Type type() const { return type_; }
    bool IsNull() const { return type_ == Type::Null; }
    bool IsBool() const { return type_ == Type::Bool; }
    bool IsNumber() const { return type_ == Type::Number; }
    bool IsString() const { return type_ == Type::String; }
    bool IsArray() const { return type_ == Type::Array; }
    bool IsObject() const { return type_ == Type::Object; }

    bool AsBool(bool fallback = false) const { return type_ == Type::Bool ? bool_ : fallback; }
    double AsNumber(double fallback = 0.0) const { return type_ == Type::Number ? num_ : fallback; }
    const std::string& AsString() const { return str_; }

    // Arrays
    size_t size() const { return type_ == Type::Array ? arr_.size() : type_ == Type::Object ? keys_.size() : 0; }
    const Value& operator[](size_t i) const { return type_ == Type::Array && i < arr_.size() ? arr_[i] : Null(); }
    Value& Push(Value v) {
        if (type_ != Type::Array) *this = Array();
        arr_.push_back(std::move(v));
        return arr_.back();
    }
    const std::vector<Value>& items() const { return arr_; }  // array items (object values for objects)

    // Objects
    const Value* Find(const std::string& key) const;
    bool Has(const std::string& key) const { return Find(key) != nullptr; }
    const Value& operator[](const std::string& key) const {
        const Value* v = Find(key);
        return v ? *v : Null();
    }
    const Value& operator[](const char* key) const { return (*this)[std::string(key)]; }
    Value& Set(const std::string& key, Value v);
    // Object members in insertion order: KeyAt(i), ValueAt(i) for i < size().
    const std::string& KeyAt(size_t i) const { return keys_[i]; }
    const Value& ValueAt(size_t i) const { return arr_[i]; }

    static const Value& Null() {
        static const Value n;
        return n;
    }

private:
    Type type_ = Type::Null;
    bool bool_ = false;
    double num_ = 0.0;
    std::string str_;
    std::vector<Value> arr_;         // array items, or object values
    std::vector<std::string> keys_;  // object keys (same index as arr_)
};

inline const Value* Value::Find(const std::string& key) const {
    if (type_ != Type::Object) return nullptr;
    for (size_t i = 0; i < keys_.size(); ++i)
        if (keys_[i] == key) return &arr_[i];
    return nullptr;
}

inline Value& Value::Set(const std::string& key, Value v) {
    if (type_ != Type::Object) *this = Object();
    for (size_t i = 0; i < keys_.size(); ++i)
        if (keys_[i] == key) return arr_[i] = std::move(v);
    keys_.push_back(key);
    arr_.push_back(std::move(v));
    return arr_.back();
}

struct Error {
    std::string message;
    int line = 0, column = 0;  // 1-based position of the problem
};

constexpr int kMaxDepth = 256;

namespace detail {
class Parser {
public:
    Parser(const std::string& t, Error& e) : s_(t), err_(e) {}

    bool Document(Value& out) {
        SkipWs();
        if (!ParseValue(out, 0)) return false;
        SkipWs();
        if (i_ != s_.size()) return Fail("unexpected text after the JSON value");
        return true;
    }

private:
    const std::string& s_;
    Error& err_;
    size_t i_ = 0;

    bool Fail(const char* msg) {
        int line = 1, col = 1;
        for (size_t k = 0; k < i_ && k < s_.size(); ++k) {
            if (s_[k] == '\n') {
                ++line;
                col = 1;
            } else if ((static_cast<unsigned char>(s_[k]) & 0xC0) != 0x80) {
                ++col;  // count UTF-8 code points, not bytes
            }
        }
        err_.message = msg;
        err_.line = line;
        err_.column = col;
        return false;
    }
    void SkipWs() {
        while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\t' || s_[i_] == '\n' || s_[i_] == '\r')) ++i_;
    }
    bool Literal(const char* word) {
        size_t k = 0;
        while (word[k]) {
            if (i_ + k >= s_.size() || s_[i_ + k] != word[k]) return false;
            ++k;
        }
        i_ += k;
        return true;
    }

    bool ParseValue(Value& out, int depth) {
        if (depth > kMaxDepth) return Fail("nesting too deep");
        if (i_ >= s_.size()) return Fail("unexpected end of input");
        const char c = s_[i_];
        if (c == '{') return ParseObject(out, depth);
        if (c == '[') return ParseArray(out, depth);
        if (c == '"') {
            std::string str;
            if (!ParseString(str)) return false;
            out = Value(std::move(str));
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) return ParseNumber(out);
        if (Literal("true")) {
            out = Value(true);
            return true;
        }
        if (Literal("false")) {
            out = Value(false);
            return true;
        }
        if (Literal("null")) {
            out = Value();
            return true;
        }
        return Fail("expected a value");
    }

    bool ParseObject(Value& out, int depth) {
        out = Value::Object();
        ++i_;  // {
        SkipWs();
        if (i_ < s_.size() && s_[i_] == '}') {
            ++i_;
            return true;
        }
        for (;;) {
            SkipWs();
            if (i_ >= s_.size() || s_[i_] != '"') return Fail("expected a member name in double quotes");
            std::string key;
            const size_t keyStart = i_;
            if (!ParseString(key)) return false;
            if (out.Has(key)) {
                i_ = keyStart;  // point at the repeated name
                return Fail("duplicate member name");
            }
            SkipWs();
            if (i_ >= s_.size() || s_[i_] != ':') return Fail("expected ':' after the member name");
            ++i_;
            SkipWs();
            Value v;
            if (!ParseValue(v, depth + 1)) return false;
            out.Set(key, std::move(v));
            SkipWs();
            if (i_ < s_.size() && s_[i_] == ',') {
                ++i_;
                continue;
            }
            if (i_ < s_.size() && s_[i_] == '}') {
                ++i_;
                return true;
            }
            return Fail("expected ',' or '}' in object");
        }
    }

    bool ParseArray(Value& out, int depth) {
        out = Value::Array();
        ++i_;  // [
        SkipWs();
        if (i_ < s_.size() && s_[i_] == ']') {
            ++i_;
            return true;
        }
        for (;;) {
            SkipWs();
            Value v;
            if (!ParseValue(v, depth + 1)) return false;
            out.Push(std::move(v));
            SkipWs();
            if (i_ < s_.size() && s_[i_] == ',') {
                ++i_;
                continue;
            }
            if (i_ < s_.size() && s_[i_] == ']') {
                ++i_;
                return true;
            }
            return Fail("expected ',' or ']' in array");
        }
    }

    static void PutUtf8(std::string& o, uint32_t cp) {
        if (cp < 0x80) {
            o += static_cast<char>(cp);
        } else if (cp < 0x800) {
            o += static_cast<char>(0xC0 | (cp >> 6));
            o += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            o += static_cast<char>(0xE0 | (cp >> 12));
            o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            o += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            o += static_cast<char>(0xF0 | (cp >> 18));
            o += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            o += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    bool Hex4(uint32_t& v) {
        v = 0;
        for (int k = 0; k < 4; ++k) {
            if (i_ >= s_.size()) return Fail("unexpected end of input in \\u escape");
            const char h = s_[i_++];
            v <<= 4;
            if (h >= '0' && h <= '9')
                v |= static_cast<uint32_t>(h - '0');
            else if (h >= 'a' && h <= 'f')
                v |= static_cast<uint32_t>(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F')
                v |= static_cast<uint32_t>(h - 'A' + 10);
            else
                return Fail("invalid hex digit in \\u escape");
        }
        return true;
    }

    bool ParseString(std::string& out) {
        ++i_;  // opening quote
        for (;;) {
            if (i_ >= s_.size()) return Fail("unterminated string");
            const char c = s_[i_];
            if (c == '"') {
                ++i_;
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20) return Fail("control character in string (escape it)");
            if (c != '\\') {
                out += c;
                ++i_;
                continue;
            }
            ++i_;
            if (i_ >= s_.size()) return Fail("unterminated escape");
            const char e = s_[i_++];
            switch (e) {
            case '"':
                out += '"';
                break;
            case '\\':
                out += '\\';
                break;
            case '/':
                out += '/';
                break;
            case 'b':
                out += '\b';
                break;
            case 'f':
                out += '\f';
                break;
            case 'n':
                out += '\n';
                break;
            case 'r':
                out += '\r';
                break;
            case 't':
                out += '\t';
                break;
            case 'u': {
                uint32_t cp;
                if (!Hex4(cp)) return false;
                if (cp >= 0xD800 && cp <= 0xDBFF) {  // surrogate pair
                    uint32_t lo;
                    if (i_ + 1 >= s_.size() || s_[i_] != '\\' || s_[i_ + 1] != 'u')
                        return Fail("unpaired high surrogate in \\u escape");
                    i_ += 2;
                    if (!Hex4(lo)) return false;
                    if (lo < 0xDC00 || lo > 0xDFFF) return Fail("invalid low surrogate in \\u escape");
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                    return Fail("unpaired low surrogate in \\u escape");
                }
                PutUtf8(out, cp);
                break;
            }
            default:
                --i_;
                return Fail("invalid escape in string");
            }
        }
    }

    bool ParseNumber(Value& out) {
        const size_t start = i_;
        if (s_[i_] == '-') ++i_;
        auto digits = [&]() {
            const size_t b = i_;
            while (i_ < s_.size() && s_[i_] >= '0' && s_[i_] <= '9') ++i_;
            return i_ - b;
        };
        if (i_ < s_.size() && s_[i_] == '0') {
            ++i_;
        } else if (digits() == 0) {
            return Fail("invalid number");
        }
        if (i_ < s_.size() && s_[i_] == '.') {
            ++i_;
            if (digits() == 0) return Fail("expected digits after the decimal point");
        }
        if (i_ < s_.size() && (s_[i_] == 'e' || s_[i_] == 'E')) {
            ++i_;
            if (i_ < s_.size() && (s_[i_] == '+' || s_[i_] == '-')) ++i_;
            if (digits() == 0) return Fail("expected digits in the exponent");
        }
        const std::string text = s_.substr(start, i_ - start);
        const double v = std::strtod(text.c_str(), nullptr);
        if (!std::isfinite(v)) {
            i_ = start;
            return Fail("number out of range");
        }
        out = Value(v);
        return true;
    }
};

inline void Escape(std::string& o, const std::string& s) {
    o += '"';
    for (const char ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        switch (c) {
        case '"':
            o += "\\\"";
            break;
        case '\\':
            o += "\\\\";
            break;
        case '\n':
            o += "\\n";
            break;
        case '\r':
            o += "\\r";
            break;
        case '\t':
            o += "\\t";
            break;
        case '\b':
            o += "\\b";
            break;
        case '\f':
            o += "\\f";
            break;
        default:
            if (c < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof buf, "\\u%04x", c);
                o += buf;
            } else {
                o += ch;
            }
        }
    }
    o += '"';
}

inline void Number(std::string& o, double d) {
    if (!std::isfinite(d)) {  // JSON has no NaN or infinity
        o += "null";
        return;
    }
    char buf[32];
    // Shortest representation that round-trips: try 15, 16, then 17 significant digits.
    for (int prec = 15; prec <= 17; ++prec) {
        std::snprintf(buf, sizeof buf, "%.*g", prec, d);
        if (std::strtod(buf, nullptr) == d) break;
    }
    o += buf;
}

inline void Write(std::string& o, const Value& v, int indent, int level) {
    const auto newline = [&](int lv) {
        if (indent <= 0) return;
        o += '\n';
        o.append(static_cast<size_t>(indent) * static_cast<size_t>(lv), ' ');
    };
    switch (v.type()) {
    case Type::Null:
        o += "null";
        break;
    case Type::Bool:
        o += v.AsBool() ? "true" : "false";
        break;
    case Type::Number:
        Number(o, v.AsNumber());
        break;
    case Type::String:
        Escape(o, v.AsString());
        break;
    case Type::Array: {
        if (v.size() == 0) {
            o += "[]";
            break;
        }
        o += '[';
        bool first = true;
        for (const Value& x : v.items()) {
            if (!first) o += ',';
            first = false;
            newline(level + 1);
            Write(o, x, indent, level + 1);
        }
        newline(level);
        o += ']';
        break;
    }
    case Type::Object: {
        if (v.size() == 0) {
            o += "{}";
            break;
        }
        o += '{';
        bool first = true;
        for (size_t k = 0; k < v.size(); ++k) {
            if (!first) o += ',';
            first = false;
            newline(level + 1);
            Escape(o, v.KeyAt(k));
            o += indent > 0 ? ": " : ":";
            Write(o, v.ValueAt(k), indent, level + 1);
        }
        newline(level);
        o += '}';
        break;
    }
    }
}
}  // namespace detail

/** Parses a complete JSON document. On failure returns false and fills `err` (message, 1-based line and column). */
inline bool Parse(const std::string& text, Value& out, Error& err) {
    detail::Parser p(text, err);
    Value v;
    if (!p.Document(v)) return false;
    out = std::move(v);
    return true;
}

/** Serializes a value. indent > 0 pretty-prints with that many spaces per level; 0 writes one line. */
inline std::string Dump(const Value& v, int indent = 2) {
    std::string o;
    detail::Write(o, v, indent, 0);
    return o;
}

}  // namespace json
}  // namespace wb

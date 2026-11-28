#pragma once
// Minimal strict JSON value + parser/serializer (UTF-8). Used for fixtures, import/export and
// settings. Rejects trailing garbage, invalid escapes and lone surrogates.
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace bgtv::json {

struct Value;
using Array = std::vector<Value>;
using Object = std::vector<std::pair<std::string, Value>>;  // keeps key order

struct Value {
    std::variant<std::nullptr_t, bool, double, std::string, std::shared_ptr<Array>, std::shared_ptr<Object>> v{nullptr};

    Value() = default;
    Value(std::nullptr_t) {}
    Value(bool b) : v(b) {}
    Value(double d) : v(d) {}
    Value(int i) : v(static_cast<double>(i)) {}
    Value(std::int64_t i) : v(static_cast<double>(i)) {}
    Value(const char* s) : v(std::string(s)) {}
    Value(std::string s) : v(std::move(s)) {}
    Value(Array a) : v(std::make_shared<Array>(std::move(a))) {}
    Value(Object o) : v(std::make_shared<Object>(std::move(o))) {}

    bool is_null() const { return std::holds_alternative<std::nullptr_t>(v); }
    bool is_bool() const { return std::holds_alternative<bool>(v); }
    bool is_number() const { return std::holds_alternative<double>(v); }
    bool is_string() const { return std::holds_alternative<std::string>(v); }
    bool is_array() const { return std::holds_alternative<std::shared_ptr<Array>>(v); }
    bool is_object() const { return std::holds_alternative<std::shared_ptr<Object>>(v); }

    bool as_bool(bool def = false) const { return is_bool() ? std::get<bool>(v) : def; }
    double as_number(double def = 0) const { return is_number() ? std::get<double>(v) : def; }
    std::string as_string(const std::string& def = {}) const { return is_string() ? std::get<std::string>(v) : def; }
    const Array& as_array() const {
        static const Array empty;
        return is_array() ? *std::get<std::shared_ptr<Array>>(v) : empty;
    }
    const Object& as_object() const {
        static const Object empty;
        return is_object() ? *std::get<std::shared_ptr<Object>>(v) : empty;
    }
    const Value* find(const std::string& key) const {
        if (!is_object()) return nullptr;
        for (const auto& kv : *std::get<std::shared_ptr<Object>>(v))
            if (kv.first == key) return &kv.second;
        return nullptr;
    }
    const Value& operator[](const std::string& key) const {
        static const Value nul;
        const Value* p = find(key);
        return p ? *p : nul;
    }
    bool has(const std::string& key) const { return find(key) != nullptr; }
};

class ParseError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

namespace detail {
struct Parser {
    const std::string& s;
    std::size_t i = 0;
    int depth = 0;
    explicit Parser(const std::string& str) : s(str) {}
    [[noreturn]] void fail(const char* m) { throw ParseError(std::string(m) + " at " + std::to_string(i)); }
    void ws() {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i;
    }
    bool lit(const char* t) {
        std::size_t n = std::char_traits<char>::length(t);
        if (s.compare(i, n, t) == 0) { i += n; return true; }
        return false;
    }
    static void put_utf8(std::string& o, std::uint32_t c) {
        if (c < 0x80) o.push_back(char(c));
        else if (c < 0x800) { o.push_back(char(0xC0 | (c >> 6))); o.push_back(char(0x80 | (c & 0x3F))); }
        else if (c < 0x10000) { o.push_back(char(0xE0 | (c >> 12))); o.push_back(char(0x80 | ((c >> 6) & 0x3F))); o.push_back(char(0x80 | (c & 0x3F))); }
        else { o.push_back(char(0xF0 | (c >> 18))); o.push_back(char(0x80 | ((c >> 12) & 0x3F))); o.push_back(char(0x80 | ((c >> 6) & 0x3F))); o.push_back(char(0x80 | (c & 0x3F))); }
    }
    std::uint32_t hex4() {
        if (i + 4 > s.size()) fail("bad \\u");
        std::uint32_t v = 0;
        for (int k = 0; k < 4; ++k) {
            char c = s[i++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= c - '0';
            else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
            else fail("bad hex");
        }
        return v;
    }
    std::string str() {
        if (s[i] != '"') fail("expected string");
        ++i;
        std::string o;
        while (true) {
            if (i >= s.size()) fail("unterminated string");
            char c = s[i++];
            if (c == '"') break;
            if (static_cast<unsigned char>(c) < 0x20) fail("control char in string");
            if (c != '\\') { o.push_back(c); continue; }
            if (i >= s.size()) fail("bad escape");
            char e = s[i++];
            switch (e) {
                case '"': o.push_back('"'); break;
                case '\\': o.push_back('\\'); break;
                case '/': o.push_back('/'); break;
                case 'b': o.push_back('\b'); break;
                case 'f': o.push_back('\f'); break;
                case 'n': o.push_back('\n'); break;
                case 'r': o.push_back('\r'); break;
                case 't': o.push_back('\t'); break;
                case 'u': {
                    std::uint32_t c1 = hex4();
                    if (c1 >= 0xD800 && c1 <= 0xDBFF) {
                        if (!lit("\\u")) fail("lone surrogate");
                        std::uint32_t c2 = hex4();
                        if (c2 < 0xDC00 || c2 > 0xDFFF) fail("bad surrogate");
                        c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                    } else if (c1 >= 0xDC00 && c1 <= 0xDFFF) {
                        fail("lone surrogate");
                    }
                    put_utf8(o, c1);
                    break;
                }
                default: fail("bad escape");
            }
        }
        return o;
    }
    Value val() {
        if (++depth > 64) fail("too deep");
        ws();
        if (i >= s.size()) fail("unexpected end");
        Value out;
        char c = s[i];
        if (c == '{') {
            ++i;
            Object o;
            ws();
            if (i < s.size() && s[i] == '}') { ++i; }
            else {
                while (true) {
                    ws();
                    std::string k = str();
                    ws();
                    if (i >= s.size() || s[i] != ':') fail("expected :");
                    ++i;
                    o.emplace_back(std::move(k), val());
                    ws();
                    if (i < s.size() && s[i] == ',') { ++i; continue; }
                    if (i < s.size() && s[i] == '}') { ++i; break; }
                    fail("expected , or }");
                }
            }
            out = Value(std::move(o));
        } else if (c == '[') {
            ++i;
            Array a;
            ws();
            if (i < s.size() && s[i] == ']') { ++i; }
            else {
                while (true) {
                    a.push_back(val());
                    ws();
                    if (i < s.size() && s[i] == ',') { ++i; continue; }
                    if (i < s.size() && s[i] == ']') { ++i; break; }
                    fail("expected , or ]");
                }
            }
            out = Value(std::move(a));
        } else if (c == '"') {
            out = Value(str());
        } else if (lit("true")) {
            out = Value(true);
        } else if (lit("false")) {
            out = Value(false);
        } else if (lit("null")) {
            out = Value(nullptr);
        } else {
            std::size_t st = i;
            if (s[i] == '-') ++i;
            while (i < s.size() && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.' || s[i] == 'e' || s[i] == 'E' ||
                                    s[i] == '+' || s[i] == '-'))
                ++i;
            if (st == i) fail("unexpected token");
            try {
                out = Value(std::stod(s.substr(st, i - st)));
            } catch (...) {
                fail("bad number");
            }
        }
        --depth;
        return out;
    }
};
inline void escape(std::string& o, const std::string& s) {
    o.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) {
                    char b[8];
                    snprintf(b, sizeof b, "\\u%04x", c);
                    o += b;
                } else {
                    o.push_back(static_cast<char>(c));
                }
        }
    }
    o.push_back('"');
}
inline void dump(std::string& o, const Value& v, int indent, int level) {
    auto nl = [&](int l) {
        if (indent < 0) return;
        o.push_back('\n');
        o.append(static_cast<std::size_t>(indent * l), ' ');
    };
    if (v.is_null()) o += "null";
    else if (v.is_bool()) o += v.as_bool() ? "true" : "false";
    else if (v.is_number()) {
        double d = v.as_number();
        if (d == static_cast<double>(static_cast<std::int64_t>(d)) && d < 9e15 && d > -9e15) o += std::to_string(static_cast<std::int64_t>(d));
        else {
            char b[32];
            snprintf(b, sizeof b, "%.17g", d);
            o += b;
        }
    } else if (v.is_string()) escape(o, v.as_string());
    else if (v.is_array()) {
        const auto& a = v.as_array();
        o.push_back('[');
        for (std::size_t k = 0; k < a.size(); ++k) {
            if (k) o.push_back(',');
            nl(level + 1);
            dump(o, a[k], indent, level + 1);
        }
        if (!a.empty()) nl(level);
        o.push_back(']');
    } else {
        const auto& ob = v.as_object();
        o.push_back('{');
        for (std::size_t k = 0; k < ob.size(); ++k) {
            if (k) o.push_back(',');
            nl(level + 1);
            escape(o, ob[k].first);
            o += indent < 0 ? ":" : ": ";
            dump(o, ob[k].second, indent, level + 1);
        }
        if (!ob.empty()) nl(level);
        o.push_back('}');
    }
}
}  // namespace detail

inline Value parse(const std::string& text) {
    detail::Parser p(text);
    std::size_t start = 0;
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF)
        start = 3;
    p.i = start;
    Value v = p.val();
    p.ws();
    if (p.i != text.size()) p.fail("trailing data");
    return v;
}

inline std::string dump(const Value& v, int indent = 2) {
    std::string o;
    detail::dump(o, v, indent, 0);
    return o;
}

}  // namespace bgtv::json

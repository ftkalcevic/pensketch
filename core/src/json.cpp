#include "pensketch/json.h"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace pensketch::json {

// ---- Value ----------------------------------------------------------------

namespace {
[[noreturn]] void typeError(const char* want) {
    throw std::runtime_error(std::string("JSON value is not ") + want);
}
}  // namespace

bool Value::asBool() const {
    if (auto p = std::get_if<bool>(&v_)) return *p;
    typeError("a boolean");
}
double Value::asNumber() const {
    if (auto p = std::get_if<double>(&v_)) return *p;
    typeError("a number");
}
const std::string& Value::asString() const {
    if (auto p = std::get_if<std::string>(&v_)) return *p;
    typeError("a string");
}
const Array& Value::asArray() const {
    if (auto p = std::get_if<Array>(&v_)) return *p;
    typeError("an array");
}
Array& Value::asArray() {
    if (auto p = std::get_if<Array>(&v_)) return *p;
    typeError("an array");
}
const Object& Value::asObject() const {
    if (auto p = std::get_if<Object>(&v_)) return *p;
    typeError("an object");
}
Object& Value::asObject() {
    if (auto p = std::get_if<Object>(&v_)) return *p;
    typeError("an object");
}

const Value* Value::find(const std::string& key) const {
    const auto* o = std::get_if<Object>(&v_);
    if (!o) return nullptr;
    for (const auto& kv : *o)
        if (kv.first == key) return &kv.second;
    return nullptr;
}

Value& Value::set(const std::string& key, Value v) {
    if (isNull()) v_ = Object{};
    auto& o = asObject();
    for (auto& kv : o) {
        if (kv.first == key) {
            kv.second = std::move(v);
            return kv.second;
        }
    }
    o.emplace_back(key, std::move(v));
    return o.back().second;
}

// ---- Parser ---------------------------------------------------------------

namespace {

class Parser {
public:
    explicit Parser(const std::string& s) : s_(s) {}

    Value parseDocument() {
        skipWs();
        Value v = parseValue(0);
        skipWs();
        if (pos_ != s_.size()) fail("unexpected text after the JSON value");
        return v;
    }

private:
    static constexpr int kMaxDepth = 256;

    [[noreturn]] void fail(const std::string& msg) { throw Error(msg, pos_); }

    void skipWs() {
        while (pos_ < s_.size() &&
               (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\n' || s_[pos_] == '\r'))
            ++pos_;
    }

    bool consume(char c) {
        if (pos_ < s_.size() && s_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }

    void expectWord(const char* w) {
        const std::size_t n = std::strlen(w);
        if (s_.compare(pos_, n, w) != 0) fail(std::string("expected '") + w + "'");
        pos_ += n;
    }

    Value parseValue(int depth) {
        if (depth > kMaxDepth) fail("nesting too deep");
        if (pos_ >= s_.size()) fail("unexpected end of input");
        const char c = s_[pos_];
        switch (c) {
            case '{': return parseObject(depth);
            case '[': return parseArray(depth);
            case '"': return Value(parseString());
            case 't': expectWord("true"); return Value(true);
            case 'f': expectWord("false"); return Value(false);
            case 'n': expectWord("null"); return Value(nullptr);
            default:
                if (c == '-' || (c >= '0' && c <= '9')) return Value(parseNumber());
                fail(std::string("unexpected character '") + c + "'");
        }
    }

    Value parseObject(int depth) {
        ++pos_;  // {
        Object obj;
        skipWs();
        if (consume('}')) return Value(std::move(obj));
        for (;;) {
            skipWs();
            if (pos_ >= s_.size() || s_[pos_] != '"') fail("expected a member name");
            std::string key = parseString();
            skipWs();
            if (!consume(':')) fail("expected ':'");
            skipWs();
            obj.emplace_back(std::move(key), parseValue(depth + 1));
            skipWs();
            if (consume('}')) break;
            if (!consume(',')) fail("expected ',' or '}'");
        }
        return Value(std::move(obj));
    }

    Value parseArray(int depth) {
        ++pos_;  // [
        Array arr;
        skipWs();
        if (consume(']')) return Value(std::move(arr));
        for (;;) {
            skipWs();
            arr.push_back(parseValue(depth + 1));
            skipWs();
            if (consume(']')) break;
            if (!consume(',')) fail("expected ',' or ']'");
        }
        return Value(std::move(arr));
    }

    double parseNumber() {
        const std::size_t start = pos_;
        consume('-');
        if (consume('0')) {
        } else if (pos_ < s_.size() && s_[pos_] >= '1' && s_[pos_] <= '9') {
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        } else {
            fail("bad number");
        }
        if (consume('.')) {
            if (pos_ >= s_.size() || !std::isdigit(static_cast<unsigned char>(s_[pos_])))
                fail("bad number");
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            ++pos_;
            if (!consume('+')) consume('-');
            if (pos_ >= s_.size() || !std::isdigit(static_cast<unsigned char>(s_[pos_])))
                fail("bad number");
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        }
        // strtod is locale dependent; JSON always uses '.', and the C locale is
        // the default unless the program changes it.
        const std::string text = s_.substr(start, pos_ - start);
        return std::strtod(text.c_str(), nullptr);
    }

    unsigned parseHex4() {
        if (pos_ + 4 > s_.size()) fail("bad \\u escape");
        unsigned v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = s_[pos_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<unsigned>(c - 'A' + 10);
            else fail("bad \\u escape");
        }
        return v;
    }

    static void appendUtf8(std::string& out, unsigned cp) {
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    std::string parseString() {
        ++pos_;  // opening quote
        std::string out;
        for (;;) {
            if (pos_ >= s_.size()) fail("unterminated string");
            const char c = s_[pos_++];
            if (c == '"') break;
            if (static_cast<unsigned char>(c) < 0x20) fail("control character in string");
            if (c != '\\') {
                out += c;
                continue;
            }
            if (pos_ >= s_.size()) fail("unterminated string");
            const char e = s_[pos_++];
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
                    unsigned cp = parseHex4();
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (!(consume('\\') && consume('u'))) fail("lone surrogate");
                        const unsigned lo = parseHex4();
                        if (lo < 0xDC00 || lo > 0xDFFF) fail("bad surrogate pair");
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        fail("lone surrogate");
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: fail("bad escape");
            }
        }
        return out;
    }

    const std::string& s_;
    std::size_t pos_ = 0;
};

// ---- Writer ---------------------------------------------------------------

void writeString(std::string& out, const std::string& s) {
    out += '"';
    for (const char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\u%04x", static_cast<unsigned char>(c));
                    out += buf;
                } else {
                    out += c;
                }
        }
    }
    out += '"';
}

void writeNumber(std::string& out, double d, int precision) {
    if (!std::isfinite(d)) {  // JSON has no NaN/Inf
        out += "null";
        return;
    }
    if (d == 0.0) d = 0.0;  // no "-0"
    char buf[40];
    std::snprintf(buf, sizeof buf, "%.*g", precision, d);
    // Guard against a locale that uses ',' as the decimal mark.
    for (char* p = buf; *p; ++p)
        if (*p == ',') *p = '.';
    out += buf;
}

bool allNumbers(const Array& a) {
    for (const auto& v : a)
        if (!v.isNumber()) return false;
    return true;
}

void writeValue(std::string& out, const Value& v, const WriteOptions& o, int level) {
    auto newline = [&](int lvl) {
        if (o.indent <= 0) return;
        out += '\n';
        out.append(static_cast<std::size_t>(lvl * o.indent), ' ');
    };
    switch (v.type()) {
        case Value::Type::Null: out += "null"; break;
        case Value::Type::Bool: out += v.asBool() ? "true" : "false"; break;
        case Value::Type::Number: writeNumber(out, v.asNumber(), o.precision); break;
        case Value::Type::String: writeString(out, v.asString()); break;
        case Value::Type::Array: {
            const auto& a = v.asArray();
            if (a.empty()) { out += "[]"; break; }
            const bool oneLine = o.indent <= 0 || (o.compactNumberArrays && allNumbers(a));
            out += '[';
            for (std::size_t i = 0; i < a.size(); ++i) {
                if (i) out += oneLine && o.indent > 0 ? ", " : ",";
                if (!oneLine) newline(level + 1);
                writeValue(out, a[i], o, level + 1);
            }
            if (!oneLine) newline(level);
            out += ']';
            break;
        }
        case Value::Type::Object: {
            const auto& obj = v.asObject();
            if (obj.empty()) { out += "{}"; break; }
            out += '{';
            for (std::size_t i = 0; i < obj.size(); ++i) {
                if (i) out += ',';
                newline(level + 1);
                writeString(out, obj[i].first);
                out += o.indent > 0 ? ": " : ":";
                writeValue(out, obj[i].second, o, level + 1);
            }
            newline(level);
            out += '}';
            break;
        }
    }
}

}  // namespace

Value parse(const std::string& text) { return Parser(text).parseDocument(); }

std::string write(const Value& v, const WriteOptions& opts) {
    std::string out;
    writeValue(out, v, opts, 0);
    return out;
}

}  // namespace pensketch::json

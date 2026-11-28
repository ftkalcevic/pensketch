// A small JSON value type with a parser and writer, so the core has no
// third-party dependencies. Object members keep their insertion order.
#pragma once

#include <cstddef>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace pensketch::json {

class Value;
using Array = std::vector<Value>;
using Object = std::vector<std::pair<std::string, Value>>;

class Error : public std::runtime_error {
public:
    Error(const std::string& msg, std::size_t offset)
        : std::runtime_error(msg + " at offset " + std::to_string(offset)), offset_(offset) {}
    std::size_t offset() const { return offset_; }

private:
    std::size_t offset_;
};

class Value {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Value() = default;
    Value(std::nullptr_t) {}
    Value(bool b) : v_(b) {}
    Value(int n) : v_(static_cast<double>(n)) {}
    Value(long long n) : v_(static_cast<double>(n)) {}
    Value(unsigned long long n) : v_(static_cast<double>(n)) {}
    Value(double n) : v_(n) {}
    Value(const char* s) : v_(std::string(s)) {}
    Value(std::string s) : v_(std::move(s)) {}
    Value(Array a) : v_(std::move(a)) {}
    Value(Object o) : v_(std::move(o)) {}

    Type type() const { return static_cast<Type>(v_.index()); }
    bool isNull() const { return type() == Type::Null; }
    bool isBool() const { return type() == Type::Bool; }
    bool isNumber() const { return type() == Type::Number; }
    bool isString() const { return type() == Type::String; }
    bool isArray() const { return type() == Type::Array; }
    bool isObject() const { return type() == Type::Object; }

    // Typed access; throw std::runtime_error on the wrong type.
    bool asBool() const;
    double asNumber() const;
    const std::string& asString() const;
    const Array& asArray() const;
    Array& asArray();
    const Object& asObject() const;
    Object& asObject();

    // Object member lookup; null if absent or not an object.
    const Value* find(const std::string& key) const;
    // Adds or replaces a member (turns a null value into an object).
    Value& set(const std::string& key, Value v);

    bool operator==(const Value& o) const { return v_ == o.v_; }
    bool operator!=(const Value& o) const { return !(*this == o); }

private:
    std::variant<std::nullptr_t, bool, double, std::string, Array, Object> v_;
};

// Parses a complete JSON text. Throws json::Error with the byte offset.
Value parse(const std::string& text);

struct WriteOptions {
    int indent = 0;          // 0 = compact; otherwise spaces per level
    int precision = 6;       // significant digits for numbers
    // Arrays whose elements are all numbers stay on one line when indenting.
    bool compactNumberArrays = true;
};

std::string write(const Value& v, const WriteOptions& opts = {});

}  // namespace pensketch::json

#include "pensketch/json.h"
#include "testing.h"

#include <limits>

using namespace pensketch;

TEST(Json, ParsesScalars) {
    CHECK(json::parse("null").isNull());
    CHECK(json::parse("true").asBool());
    CHECK(!json::parse("false").asBool());
    CHECK_NEAR(json::parse("-12.5e2").asNumber(), -1250, 0);
    CHECK_NEAR(json::parse("0").asNumber(), 0, 0);
    CHECK_EQ(json::parse("\"hi\"").asString(), std::string("hi"));
    CHECK_NEAR(json::parse("  \n 42 \t").asNumber(), 42, 0);
}

TEST(Json, ParsesNested) {
    const json::Value v = json::parse(R"({"a":[1,2,{"b":null}],"c":"d","e":{}})");
    CHECK(v.isObject());
    CHECK_EQ(v.find("a")->asArray().size(), std::size_t(3));
    CHECK(v.find("a")->asArray()[2].find("b")->isNull());
    CHECK_EQ(v.find("c")->asString(), std::string("d"));
    CHECK(v.find("e")->asObject().empty());
    CHECK(v.find("zzz") == nullptr);
}

TEST(Json, KeepsMemberOrder) {
    const json::Value v = json::parse(R"({"z":1,"a":2,"m":3})");
    const auto& o = v.asObject();
    CHECK_EQ(o[0].first, std::string("z"));
    CHECK_EQ(o[1].first, std::string("a"));
    CHECK_EQ(o[2].first, std::string("m"));
}

TEST(Json, StringEscapes) {
    const json::Value v = json::parse(R"("a\"b\\c\/d\n\t\u00e9\ud83d\ude00")");
    CHECK_EQ(v.asString(), std::string("a\"b\\c/d\n\t\xc3\xa9\xf0\x9f\x98\x80"));
}

TEST(Json, RejectsBadInput) {
    const char* bad[] = {"", "{", "[1,]", "{\"a\" 1}", "tru", "01", "1.", "-", "\"abc",
                         "[1 2]", "{\"a\":1,}", "\"\\x\"", "\"\\ud800\"", "1 2", "{1:2}",
                         "\"tab\there\""};
    for (const char* s : bad) CHECK_THROWS(json::parse(s), json::Error);
}

TEST(Json, ErrorReportsOffset) {
    try {
        json::parse("[1, 2, x]");
        CHECK(false);
    } catch (const json::Error& e) {
        CHECK_EQ(e.offset(), std::size_t(7));
    }
}

TEST(Json, RejectsDeepNesting) {
    std::string s(1000, '[');
    s += std::string(1000, ']');
    CHECK_THROWS(json::parse(s), json::Error);
}

TEST(Json, WriteCompact) {
    json::Value v;
    v.set("a", 1);
    v.set("b", json::Array{true, nullptr, "x"});
    CHECK_EQ(json::write(v), std::string(R"({"a":1,"b":[true,null,"x"]})"));
}

TEST(Json, WriteIndentedKeepsNumberArraysOnOneLine) {
    json::Value v;
    v.set("p", json::Array{1, 2.5});
    json::WriteOptions o;
    o.indent = 2;
    CHECK_EQ(json::write(v, o), std::string("{\n  \"p\": [1, 2.5]\n}"));
}

TEST(Json, WriteEscapesAndSpecialNumbers) {
    // Expected text kept outside the macro: MSVC mis-parses a raw string holding
    // "\u0001" when CHECK_EQ stringizes its arguments (C2017/C3850).
    const std::string expected = R"("a\"\n\u0001")";
    CHECK_EQ(json::write(json::Value("a\"\n\x01")), expected);
    CHECK_EQ(json::write(json::Value(-0.0)), std::string("0"));
    CHECK_EQ(json::write(json::Value(std::numeric_limits<double>::infinity())), std::string("null"));
}

TEST(Json, RoundTrip) {
    const std::string text =
        R"({"name":"caf\u00e9","n":[0.125,-3,1e+20],"o":{"t":true,"f":false,"z":null}})";
    const json::Value v = json::parse(text);
    CHECK(json::parse(json::write(v)) == v);
    json::WriteOptions o;
    o.indent = 3;
    CHECK(json::parse(json::write(v, o)) == v);
}

TEST(Json, SetReplacesExisting) {
    json::Value v;
    v.set("a", 1);
    v.set("a", 2);
    CHECK_EQ(v.asObject().size(), std::size_t(1));
    CHECK_NEAR(v.find("a")->asNumber(), 2, 0);
}

TEST(Json, WrongTypeAccessThrows) {
    const json::Value v(3.0);
    CHECK_THROWS(v.asString(), std::runtime_error);
    CHECK_THROWS(v.asArray(), std::runtime_error);
    CHECK(v.find("x") == nullptr);
}

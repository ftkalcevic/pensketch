// A tiny self-contained test framework (no external dependencies).
//   TEST(Suite, Name) { CHECK(cond); CHECK_EQ(a, b); CHECK_NEAR(a, b, tol); }
// Run the executable with an optional filter: pensketch_tests Json
#pragma once

#include <cmath>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

namespace testing {

struct TestCase {
    const char* suite;
    const char* name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

inline int& failures() {
    static int n = 0;
    return n;
}

struct Registrar {
    Registrar(const char* suite, const char* name, std::function<void()> fn) {
        registry().push_back({suite, name, std::move(fn)});
    }
};

inline void reportFailure(const char* file, int line, const std::string& what) {
    ++failures();
    std::cerr << "  FAILED " << file << ":" << line << ": " << what << "\n";
}

template <typename T>
std::string show(const T& v) {
    std::ostringstream os;
    if constexpr (std::is_enum_v<T>) {
        os << static_cast<long long>(v);
    } else {
        os << v;
    }
    return os.str();
}

}  // namespace testing

#define TEST_CONCAT2(a, b) a##b
#define TEST_CONCAT(a, b) TEST_CONCAT2(a, b)

#define TEST(suite, name)                                                         \
    static void TEST_CONCAT(test_##suite##_, name)();                             \
    static ::testing::Registrar TEST_CONCAT(reg_##suite##_, name)(                \
        #suite, #name, &TEST_CONCAT(test_##suite##_, name));                      \
    static void TEST_CONCAT(test_##suite##_, name)()

#define CHECK(cond)                                                               \
    do {                                                                          \
        if (!(cond)) ::testing::reportFailure(__FILE__, __LINE__, "CHECK(" #cond ")"); \
    } while (0)

#define CHECK_EQ(a, b)                                                            \
    do {                                                                          \
        const auto va_ = (a);                                                    \
        const auto vb_ = (b);                                                    \
        if (!(va_ == vb_))                                                        \
            ::testing::reportFailure(__FILE__, __LINE__,                          \
                                     std::string(#a " == " #b " (") +             \
                                         ::testing::show(va_) + " vs " +          \
                                         ::testing::show(vb_) + ")");             \
    } while (0)

#define CHECK_NEAR(a, b, tol)                                                     \
    do {                                                                          \
        const double va_ = (a);                                                   \
        const double vb_ = (b);                                                   \
        if (!(std::fabs(va_ - vb_) <= (tol)))                                     \
            ::testing::reportFailure(__FILE__, __LINE__,                          \
                                     std::string(#a " ~= " #b " (") +             \
                                         ::testing::show(va_) + " vs " +          \
                                         ::testing::show(vb_) + ")");             \
    } while (0)

#define CHECK_THROWS(expr, ExType)                                                \
    do {                                                                          \
        bool threw_ = false;                                                      \
        try {                                                                     \
            (void)(expr);                                                         \
        } catch (const ExType&) {                                                 \
            threw_ = true;                                                        \
        } catch (...) {                                                           \
        }                                                                         \
        if (!threw_)                                                              \
            ::testing::reportFailure(__FILE__, __LINE__,                          \
                                     "expected " #expr " to throw " #ExType);     \
    } while (0)

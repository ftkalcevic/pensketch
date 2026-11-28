#include <cstring>
#include <exception>

#include "testing.h"

int main(int argc, char** argv) {
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0;
    int failedTests = 0;
    for (const auto& t : testing::registry()) {
        const std::string full = std::string(t.suite) + "." + t.name;
        if (filter && full.find(filter) == std::string::npos) continue;
        const int before = testing::failures();
        try {
            t.fn();
        } catch (const std::exception& e) {
            testing::reportFailure(t.suite, 0, std::string("unexpected exception: ") + e.what());
        } catch (...) {
            testing::reportFailure(t.suite, 0, "unexpected unknown exception");
        }
        ++run;
        const bool ok = testing::failures() == before;
        if (!ok) ++failedTests;
        std::cout << (ok ? "[ ok ] " : "[FAIL] ") << full << "\n";
    }
    std::cout << "\n" << run << " tests, " << failedTests << " failed\n";
    return failedTests == 0 && run > 0 ? 0 : 1;
}

#include "pensketch/pen_stats.h"
#include "testing.h"

using namespace pensketch;

TEST(PenStats, CountsOverWindow) {
    PenStats s(1000);
    // 100 messages over one second, 3 points each.
    for (int i = 0; i < 100; ++i) s.addMessage(i * 10.0, 3);
    CHECK_NEAR(s.messagesPerSecond(995), 100, 1e-9);
    CHECK_NEAR(s.pointsPerSecond(995), 300, 1e-9);
}

TEST(PenStats, OldSamplesExpire) {
    PenStats s(1000);
    for (int i = 0; i < 10; ++i) s.addMessage(i * 10.0, 1);
    CHECK_NEAR(s.messagesPerSecond(500), 10, 1e-9);
    CHECK_NEAR(s.messagesPerSecond(2000), 0, 1e-9);
}

TEST(PenStats, Reset) {
    PenStats s;
    s.addMessage(0, 5);
    s.reset();
    CHECK_NEAR(s.pointsPerSecond(1), 0, 0);
}

TEST(PenStats, ShorterWindowScales) {
    PenStats s(250);
    for (int i = 0; i < 25; ++i) s.addMessage(i * 10.0, 2);  // 100 Hz for 250 ms
    CHECK_NEAR(s.messagesPerSecond(245), 100, 1e-9);
    CHECK_NEAR(s.pointsPerSecond(245), 200, 1e-9);
}

// Measures input rates over a sliding window: how many platform events
// arrive per second, and how many points they carry once history is expanded.
// (Windows combines pen samples into fewer messages; this shows by how much.)
#pragma once

#include <deque>

namespace pensketch {

class PenStats {
public:
    explicit PenStats(double windowMs = 1000.0) : windowMs_(windowMs) {}

    // One platform message carrying `points` samples, received at timeMs.
    void addMessage(double timeMs, int points);

    // Rates over the window ending at nowMs.
    double messagesPerSecond(double nowMs);
    double pointsPerSecond(double nowMs);

    void reset() { samples_.clear(); }

private:
    struct Sample {
        double timeMs;
        int points;
    };
    void expire(double nowMs);

    std::deque<Sample> samples_;
    double windowMs_;
};

}  // namespace pensketch

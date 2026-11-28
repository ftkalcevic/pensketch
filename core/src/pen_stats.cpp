#include "pensketch/pen_stats.h"

namespace pensketch {

void PenStats::addMessage(double timeMs, int points) {
    samples_.push_back({timeMs, points});
    expire(timeMs);
}

void PenStats::expire(double nowMs) {
    while (!samples_.empty() && samples_.front().timeMs <= nowMs - windowMs_) samples_.pop_front();
}

double PenStats::messagesPerSecond(double nowMs) {
    expire(nowMs);
    return static_cast<double>(samples_.size()) * 1000.0 / windowMs_;
}

double PenStats::pointsPerSecond(double nowMs) {
    expire(nowMs);
    long long total = 0;
    for (const auto& s : samples_) total += s.points;
    return static_cast<double>(total) * 1000.0 / windowMs_;
}

}  // namespace pensketch

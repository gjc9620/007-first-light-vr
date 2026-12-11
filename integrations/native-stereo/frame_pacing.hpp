#pragma once
#include <algorithm>
#include <cstdint>
#include <optional>
#include <vector>

namespace flvr {
struct PacingReport {
    double pairsPerSecond, updatesPerSecond, p95ms, p99ms, maxMs;
    size_t intervals;
    size_t pairsWithNewUpdate;
};

// Observe completed pair submissions, including stalls between them. The
// independent game update count is not a per-texture render-tick identifier.
class FramePacing {
    std::vector<double> intervals;
    std::optional<double> start;
    double previous{};
    uint64_t firstUpdate{}, lastUpdate{};
    size_t pairsWithNewUpdate{};
public:
    FramePacing() { intervals.reserve(1024); }
    void reset() { start.reset(); intervals.clear(); }
    bool started() const { return start.has_value(); }
    std::optional<PacingReport> observe(double seconds, uint64_t updateCount) {
        if (!start) {
            start = previous = seconds;
            firstUpdate = lastUpdate = updateCount;
            pairsWithNewUpdate = 0;
            return {};
        }
        if (updateCount != lastUpdate) ++pairsWithNewUpdate;
        lastUpdate = updateCount;
        intervals.push_back((seconds - previous) * 1000.);
        previous = seconds;
        const double duration = seconds - *start;
        if (duration < 5.) return {};
        std::sort(intervals.begin(),intervals.end());
        const size_t n = intervals.size();
        auto quantile = [&](size_t pct) { return intervals[(pct*n + 99)/100 - 1]; };
        PacingReport report{n/duration,(updateCount-firstUpdate)/duration,
                            quantile(95),quantile(99),intervals.back(),n,pairsWithNewUpdate};
        start = seconds;
        firstUpdate = updateCount;
        pairsWithNewUpdate = 0;
        intervals.clear();
        return report;
    }
};
}

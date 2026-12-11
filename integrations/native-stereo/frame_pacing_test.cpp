#include "frame_pacing.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

int main() try {
    flvr::FramePacing pacing;
    for (int i = 0; i < 600; ++i) {
        if (pacing.observe(i/120.,i/2)) throw std::runtime_error("Reported a short window");
    }
    auto first = pacing.observe(5.,300);
    if (!first || first->intervals != 600 || first->pairsWithNewUpdate != 300 || std::abs(first->pairsPerSecond-120.) > 0.001 ||
        std::abs(first->updatesPerSecond-60.) > 0.001 || std::abs(first->p99ms - 1000./120) > 0.001)
        throw std::runtime_error("Conflated submission pacing with engine update cadence");
    auto stalled = pacing.observe(10.,301);
    if (!stalled || stalled->intervals != 1 || stalled->pairsWithNewUpdate != 1 || stalled->maxMs != 5000.)
        throw std::runtime_error("Lost a stall between reporting windows");
    auto missed = pacing.observe(15.,901);
    if (!missed || missed->pairsWithNewUpdate != 1 || missed->updatesPerSecond != 120.)
        throw std::runtime_error("Counted unseen updates as rendered pairs");
    pacing.reset();
    if (pacing.started() || pacing.observe(100.,900)) throw std::runtime_error("Included menu time in a fresh session");
    std::cout << "PASS: 120 submissions/s and 60 game-clock updates/s are reported independently.\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}

#include "hgport/timing.h"

#include <cmath>
#include <ctime>

namespace hgport {

FramePacer::FramePacer(double hz) : hz_(hz > 0.0 ? hz : kDsRefreshHz) {
    step_ns_ = 1e9 / hz_;
}

void FramePacer::SetRefreshHz(double hz) {
    if (hz <= 0.0) return;
    // Preserve the fractional progress across a refresh-rate change.
    const double progress = accumulator_ / step_ns_;
    hz_ = hz;
    step_ns_ = 1e9 / hz_;
    accumulator_ = progress * step_ns_;
}

void FramePacer::Reset(uint64_t now_ns) {
    last_ns_ = now_ns;
    accumulator_ = 0.0;
    started_ = true;
}

FramePacer::Step FramePacer::Advance(uint64_t now_ns, int max_steps) {
    Step step;
    step.frame_seconds = 1.0 / hz_;
    if (!started_) {
        Reset(now_ns);
        return step;
    }
    if (now_ns <= last_ns_) {
        step.alpha = accumulator_ / step_ns_;
        return step;
    }
    accumulator_ += static_cast<double>(now_ns - last_ns_);
    last_ns_ = now_ns;

    int steps = 0;
    while (accumulator_ >= step_ns_ && steps < max_steps) {
        accumulator_ -= step_ns_;
        ++steps;
    }
    if (accumulator_ >= step_ns_) {
        // Fell behind: discard the backlog instead of running the game fast.
        accumulator_ = std::fmod(accumulator_, step_ns_);
        step.dropped = true;
    }
    step.logic_steps = steps;
    step.alpha = accumulator_ / step_ns_;
    return step;
}

uint64_t NowNanoseconds() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * 1000000000ull + static_cast<uint64_t>(ts.tv_nsec);
}

}  // namespace hgport

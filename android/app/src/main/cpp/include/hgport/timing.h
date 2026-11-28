// Frame pacing.
//
// The DS runs at 59.8261 Hz and every game timer, animation and sound
// sequencer is derived from that rate. The port therefore advances the game
// logic at the original fixed rate regardless of the display refresh rate; the
// renderer may present more often, but it interpolates and never advances game
// time faster.
#ifndef HGPORT_TIMING_H
#define HGPORT_TIMING_H

#include <cstdint>

#include "hgport/common.h"

namespace hgport {

class FramePacer {
public:
    explicit FramePacer(double hz = kDsRefreshHz);

    void Reset(uint64_t now_ns);
    void SetRefreshHz(double hz);

    struct Step {
        int logic_steps = 0;     // frames to simulate this call
        double alpha = 0.0;      // interpolation factor for rendering
        double frame_seconds = 0.0;  // duration of one logic frame
        bool dropped = false;    // more than max_steps were pending
    };

    // Advances the accumulator. At most `max_steps` frames are simulated; the
    // remainder is dropped rather than run in a burst, which would speed the
    // game up after a stall.
    Step Advance(uint64_t now_ns, int max_steps = 3);

    double Hz() const { return hz_; }
    double FrameSeconds() const { return 1.0 / hz_; }
    uint64_t PendingFrames() const { return static_cast<uint64_t>(accumulator_ / step_ns_); }

private:
    double hz_;
    double step_ns_;
    double accumulator_ = 0.0;
    uint64_t last_ns_ = 0;
    bool started_ = false;
};

// Monotonic nanosecond clock (CLOCK_MONOTONIC on Android).
uint64_t NowNanoseconds();

}  // namespace hgport

#endif  // HGPORT_TIMING_H

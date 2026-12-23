#pragma once

#include <algorithm>
#include <cmath>

namespace openpickup {

/**
 * Zero-allocation linear parameter smoother for click-free audio-thread updates.
 */
class LinearSmoother {
public:
    void prepare(double sampleRate, double rampSeconds = 0.010) noexcept {
        const double sr = (sampleRate > 0.0) ? sampleRate : 48000.0;
        rampLength_ = std::max(1, static_cast<int>(std::lround(sr * rampSeconds)));
        snap(target_);
    }

    void snap(float value) noexcept {
        current_ = value;
        target_ = value;
        step_ = 0.0f;
        remaining_ = 0;
    }

    void setTarget(float value) noexcept {
        if (value == target_) {
            return;
        }
        target_ = value;
        if (rampLength_ <= 1) {
            snap(value);
            return;
        }
        remaining_ = rampLength_;
        step_ = (target_ - current_) / static_cast<float>(remaining_);
    }

    [[nodiscard]] inline float next() noexcept {
        if (remaining_ > 0) {
            current_ += step_;
            if (--remaining_ == 0) {
                current_ = target_;
                step_ = 0.0f;
            }
        }
        return current_;
    }

    [[nodiscard]] inline float current() const noexcept { return current_; }
    [[nodiscard]] inline float target() const noexcept { return target_; }
    [[nodiscard]] inline bool isSmoothing() const noexcept { return remaining_ > 0; }

private:
    float current_ = 0.0f;
    float target_ = 0.0f;
    float step_ = 0.0f;
    int remaining_ = 0;
    int rampLength_ = 480;
};

} // namespace openpickup

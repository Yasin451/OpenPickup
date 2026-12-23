#pragma once

#include <cstdint>

namespace openpickup {

/**
 * Pure C++20 zero-allocation pass-through DSP engine used for the Phase 0
 * plugin skeleton and real-time audio-thread contract verification.
 *
 * Real-time guarantees:
 * - No heap allocations, locks, or I/O in prepare(), reset(), or process().
 * - Click-free linear gain/bypass smoothing across sample rates.
 * - Zero processing latency (0 samples).
 */
class PassThroughEngine {
public:
    PassThroughEngine() noexcept = default;

    void prepare(double sampleRate, int maxBlockSize) noexcept;
    void reset() noexcept;

    void setOutputGainDb(float gainDb) noexcept;
    void setBypassed(bool bypassed) noexcept;

    void process(float* const* channels, int numChannels, int numSamples) noexcept;

    [[nodiscard]] int getLatencySamples() const noexcept { return 0; }
    [[nodiscard]] double getSampleRate() const noexcept { return sampleRate_; }
    [[nodiscard]] float getCurrentLinearGain() const noexcept { return currentGain_; }

private:
    void updateRampTarget(bool snapImmediately) noexcept;
    [[nodiscard]] static float dbToLinear(float gainDb) noexcept;

    double sampleRate_ = 48000.0;
    int maxBlockSize_ = 512;

    float outputGainDb_ = 0.0f;
    bool bypassed_ = false;

    float currentGain_ = 1.0f;
    float targetGain_ = 1.0f;
    float gainStep_ = 0.0f;
    int rampSamplesRemaining_ = 0;
    int rampLengthSamples_ = 480; // ~10 ms at 48 kHz
};

} // namespace openpickup

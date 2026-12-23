#pragma once

#include <array>

#include "dsp_core/Biquad.h"
#include "dsp_core/OpenPickupModel.h"

namespace openpickup {

/**
 * Clean-room hollowbody / semi-hollow / acoustic chamber resonator.
 * Uses minimum-phase resonant modes + Helmholtz air-cavity peak + wood shelf.
 * Zero heap allocations, 0-sample latency.
 */
class BodyResonator {
public:
    static constexpr int kMaxChannels = 2;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    void setParameters(const BodyParams& params, float bodyMix, bool snap = false) noexcept;

    [[nodiscard]] float processSample(int channel, float x) noexcept;
    void process(float* const* channels, int numChannels, int numSamples) noexcept;

    [[nodiscard]] double getMagnitudeDb(double freqHz) const noexcept;
    [[nodiscard]] bool isActive() const noexcept { return activeMix_ > 1e-4f; }

private:
    struct ChannelChain {
        BiquadFilter airPeak;
        std::array<BiquadFilter, BodyParams::kMaxModes> modes;
        BiquadFilter woodShelf;

        void reset() noexcept {
            airPeak.reset();
            for (auto& m : modes) {
                m.reset();
            }
            woodShelf.reset();
        }
    };

    double sampleRate_ = 48000.0;
    int coeffRampSamples_ = 240;
    float activeMix_ = 0.0f;
    std::array<ChannelChain, kMaxChannels> chains_;
};

} // namespace openpickup

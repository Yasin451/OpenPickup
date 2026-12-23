#pragma once

#include <array>
#include <atomic>
#include <string>
#include <string_view>

#include <RTNeural/RTNeural.h>

#include "dsp_core/Smoother.h"

namespace openpickup {

/**
 * Wait-free, zero-allocation RTNeural Causal GRU-16 residual layer.
 *
 * Architecture matches Phase 1 Method C bit-for-bit:
 *   y_out[n] = y_dsp[n] + neural_mix * Dense(GRU([x_neutral[n], y_dsp[n]]))
 *
 * Uses a lock-free 3-slot triple buffer so model weight updates from the GUI/host
 * thread never block or allocate on the real-time audio thread.
 */
class NeuralResidual {
public:
    static constexpr int kMaxChannels = 2;
    static constexpr int kHiddenSize = 16;

    using ModelType = RTNeural::ModelT<
        float,
        2,
        1,
        RTNeural::GRULayerT<float, 2, kHiddenSize>,
        RTNeural::DenseT<float, kHiddenSize, 1>
    >;

    NeuralResidual() = default;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    /**
     * Load RTNeural JSON weights off the audio thread and publish wait-free.
     * Pass empty string to disable neural residual cleanly.
     */
    bool loadWeightsFromJson(std::string_view rtneuralJson, std::string& errorOut);
    void clearWeights() noexcept;

    void setNeuralMix(float mix, bool snap = false) noexcept;

    /**
     * Real-time audio-thread processing (strictly 0 allocations, 0 locks).
     * Combines xNeutral (source-compensated input) and yDsp (Method A output)
     * in-place into yDsp.
     */
    void processInPlace(const float* const* xNeutral,
                        float* const* yDsp,
                        int numChannels,
                        int numSamples) noexcept;

    [[nodiscard]] bool hasActiveWeights() const noexcept {
        return slots_[static_cast<std::size_t>(audioIdx_)].hasWeights;
    }

    [[nodiscard]] int getLatencySamples() const noexcept { return 0; }

private:
    struct Slot {
        std::array<ModelType, kMaxChannels> models;
        bool hasWeights = false;
    };

    std::array<Slot, 3> slots_;
    int writeIdx_ = 0;
    std::atomic<int> readyIdx_{ 1 };
    std::atomic<bool> hasNewReady_{ false };
    int audioIdx_ = 2;

    LinearSmoother neuralMix_;
    LinearSmoother swapFade_;
};

} // namespace openpickup

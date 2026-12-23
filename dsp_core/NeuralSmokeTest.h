#pragma once

#include <RTNeural/RTNeural.h>

namespace openpickup {

/**
 * Compile-time RTNeural smoke-test wrapper verifying that the neural residual
 * backend compiles cleanly under C++20 and executes strictly without heap
 * allocations on the audio thread.
 */
class NeuralSmokeTest {
public:
    using ModelType = RTNeural::ModelT<
        float,
        1,
        1,
        RTNeural::DenseT<float, 1, 8>,
        RTNeural::TanhActivationT<float, 8>,
        RTNeural::DenseT<float, 8, 1>
    >;

    NeuralSmokeTest() = default;

    /**
     * Initializes deterministic non-zero weights (called off the audio thread).
     */
    void prepare();

    void reset() noexcept;

    [[nodiscard]] float processSample(float input) noexcept;
    void processBlock(float* samples, int numSamples) noexcept;

    [[nodiscard]] int getLatencySamples() const noexcept { return 0; }

private:
    ModelType model_;
    bool prepared_ = false;
};

} // namespace openpickup

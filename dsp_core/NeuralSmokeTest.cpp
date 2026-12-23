#include "dsp_core/NeuralSmokeTest.h"

#include <vector>

namespace openpickup {

void NeuralSmokeTest::prepare() {
    // Layer 0: Dense(1 -> 8)
    std::vector<std::vector<float>> w0(8, std::vector<float>(1, 0.0f));
    std::vector<float> b0(8, 0.0f);
    for (std::size_t i = 0; i < 8; ++i) {
        const float sign = (i % 2 == 0) ? 1.0f : -1.0f;
        w0[i][0] = sign * (0.25f + 0.05f * static_cast<float>(i));
        b0[i] = 0.01f * sign;
    }

    // Layer 2: Dense(8 -> 1)
    std::vector<std::vector<float>> w2(1, std::vector<float>(8, 0.0f));
    std::vector<float> b2(1, 0.0f);
    for (std::size_t i = 0; i < 8; ++i) {
        const float sign = (i % 2 == 0) ? 1.0f : -1.0f;
        w2[0][i] = sign * 0.125f;
    }

    model_.get<0>().setWeights(w0);
    model_.get<0>().setBias(b0.data());
    model_.get<2>().setWeights(w2);
    model_.get<2>().setBias(b2.data());

    model_.reset();
    prepared_ = true;
}

void NeuralSmokeTest::reset() noexcept {
    model_.reset();
}

float NeuralSmokeTest::processSample(float input) noexcept {
    if (!prepared_) {
        return input;
    }
    const float in[1] = { input };
    return model_.forward(in);
}

void NeuralSmokeTest::processBlock(float* samples, int numSamples) noexcept {
    if (samples == nullptr || numSamples <= 0 || !prepared_) {
        return;
    }
    for (int i = 0; i < numSamples; ++i) {
        samples[i] = processSample(samples[i]);
    }
}

} // namespace openpickup

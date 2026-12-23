#include "dsp_core/NeuralResidual.h"

#include <algorithm>
#include <cmath>

namespace openpickup {

void NeuralResidual::prepare(double sampleRate) noexcept {
    neuralMix_.prepare(sampleRate, 0.010);
    swapFade_.prepare(sampleRate, 0.008);
    neuralMix_.snap(1.0f);
    swapFade_.snap(1.0f);
    reset();
}

void NeuralResidual::reset() noexcept {
    for (auto& s : slots_) {
        for (auto& m : s.models) {
            m.reset();
        }
    }
}

bool NeuralResidual::loadWeightsFromJson(std::string_view rtneuralJson, std::string& errorOut) {
    errorOut.clear();
    if (rtneuralJson.empty()) {
        clearWeights();
        return true;
    }

    nlohmann::json j;
    try {
        j = nlohmann::json::parse(rtneuralJson.begin(), rtneuralJson.end());
    } catch (const std::exception& e) {
        errorOut = std::string("RTNeural JSON parse error: ") + e.what();
        return false;
    }

    if (!j.is_object() || !j.contains("layers") || !j["layers"].is_array() || j["layers"].size() != 2) {
        errorOut = "Expected RTNeural JSON with 2 layers (GRU-16 + Dense).";
        return false;
    }

    auto& slot = slots_[static_cast<std::size_t>(writeIdx_)];
    try {
        for (auto& m : slot.models) {
            m.parseJson(j, false);
            m.reset();
        }
        slot.hasWeights = true;
    } catch (const std::exception& e) {
        slot.hasWeights = false;
        errorOut = std::string("RTNeural weight load error: ") + e.what();
        return false;
    }

    writeIdx_ = readyIdx_.exchange(writeIdx_, std::memory_order_acq_rel);
    hasNewReady_.store(true, std::memory_order_release);
    return true;
}

void NeuralResidual::clearWeights() noexcept {
    auto& slot = slots_[static_cast<std::size_t>(writeIdx_)];
    slot.hasWeights = false;
    for (auto& m : slot.models) {
        m.reset();
    }
    writeIdx_ = readyIdx_.exchange(writeIdx_, std::memory_order_acq_rel);
    hasNewReady_.store(true, std::memory_order_release);
}

void NeuralResidual::setNeuralMix(float mix, bool snap) noexcept {
    const float clamped = std::clamp(mix, 0.0f, 1.0f);
    if (snap) {
        neuralMix_.snap(clamped);
    } else {
        neuralMix_.setTarget(clamped);
    }
}

void NeuralResidual::processInPlace(const float* const* xNeutral,
                                    float* const* yDsp,
                                    int numChannels,
                                    int numSamples) noexcept {
    if (hasNewReady_.exchange(false, std::memory_order_acq_rel)) {
        audioIdx_ = readyIdx_.exchange(audioIdx_, std::memory_order_acq_rel);
        for (auto& m : slots_[static_cast<std::size_t>(audioIdx_)].models) {
            m.reset();
        }
        swapFade_.snap(0.0f);
        swapFade_.setTarget(1.0f);
    }

    auto& slot = slots_[static_cast<std::size_t>(audioIdx_)];
    if (!slot.hasWeights || xNeutral == nullptr || yDsp == nullptr || numChannels <= 0 || numSamples <= 0) {
        // Still advance smoothers cleanly
        for (int i = 0; i < numSamples; ++i) {
            (void)neuralMix_.next();
            (void)swapFade_.next();
        }
        return;
    }

    // Fast path: if neuralMix is fully 0 and not smoothing, skip GRU inference to save CPU
    if (neuralMix_.current() <= 1e-5f && !neuralMix_.isSmoothing()) {
        return;
    }

    const int clampedCh = std::min(numChannels, kMaxChannels);

    // Dual-mono fast-path: guitar DI stereo tracks almost always carry identical L == R.
    // Running the GRU once when L == R halves CPU usage while preserving exact stereo processing when L != R.
    bool isDualMono = (clampedCh == 2 && xNeutral[0] != nullptr && xNeutral[1] != nullptr &&
                       yDsp[0] != nullptr && yDsp[1] != nullptr);
    if (isDualMono) {
        const int checkStep = std::max(1, numSamples / 8);
        for (int i = 0; i < numSamples; i += checkStep) {
            if (std::abs(xNeutral[0][i] - xNeutral[1][i]) > 1e-6f ||
                std::abs(yDsp[0][i] - yDsp[1][i]) > 1e-6f) {
                isDualMono = false;
                break;
            }
        }
    }

    if (isDualMono) {
        const float* xPtr = xNeutral[0];
        float* y0 = yDsp[0];
        float* y1 = yDsp[1];
        for (int i = 0; i < numSamples; ++i) {
            const float mix = neuralMix_.next() * swapFade_.next();
            if (mix <= 1e-6f) {
                continue;
            }
            alignas(RTNEURAL_DEFAULT_ALIGNMENT) float inPair[8] = { xPtr[i], y0[i], 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
            const float residual = slot.models[0].forward(inPair);
            if (std::isfinite(residual)) {
                const float delta = mix * residual;
                y0[i] += delta;
                y1[i] += delta;
            }
        }
        return;
    }

    for (int i = 0; i < numSamples; ++i) {
        const float mix = neuralMix_.next() * swapFade_.next();
        if (mix <= 1e-6f) {
            continue;
        }
        for (int ch = 0; ch < clampedCh; ++ch) {
            const float* xPtr = xNeutral[ch];
            float* yPtr = yDsp[ch];
            if (xPtr == nullptr || yPtr == nullptr) {
                continue;
            }
            alignas(RTNEURAL_DEFAULT_ALIGNMENT) float inPair[8] = { xPtr[i], yPtr[i], 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
            const float residual = slot.models[static_cast<std::size_t>(ch)].forward(inPair);
            if (std::isfinite(residual)) {
                yPtr[i] += mix * residual;
            }
        }
    }
}

} // namespace openpickup

#include "dsp_core/PassThroughEngine.h"

#include <algorithm>
#include <cmath>

namespace openpickup {

namespace {
constexpr float kMinGainDb = -60.0f;
constexpr float kMaxGainDb = 24.0f;
constexpr double kSmoothingSeconds = 0.010; // 10 ms zipper-free ramp
} // namespace

void PassThroughEngine::prepare(double sampleRate, int maxBlockSize) noexcept {
    sampleRate_ = (sampleRate > 0.0) ? sampleRate : 48000.0;
    maxBlockSize_ = (maxBlockSize > 0) ? maxBlockSize : 512;
    rampLengthSamples_ = std::max(1, static_cast<int>(std::lround(sampleRate_ * kSmoothingSeconds)));
    reset();
}

void PassThroughEngine::reset() noexcept {
    updateRampTarget(true);
}

void PassThroughEngine::setOutputGainDb(float gainDb) noexcept {
    const float clamped = std::clamp(gainDb, kMinGainDb, kMaxGainDb);
    if (clamped != outputGainDb_) {
        outputGainDb_ = clamped;
        updateRampTarget(false);
    }
}

void PassThroughEngine::setBypassed(bool bypassed) noexcept {
    if (bypassed != bypassed_) {
        bypassed_ = bypassed;
        updateRampTarget(false);
    }
}

void PassThroughEngine::process(float* const* channels, int numChannels, int numSamples) noexcept {
    if (channels == nullptr || numChannels <= 0 || numSamples <= 0) {
        return;
    }

    if (rampSamplesRemaining_ <= 0) {
        const float gain = currentGain_;
        if (gain == 1.0f) {
            return;
        }
        for (int ch = 0; ch < numChannels; ++ch) {
            float* data = channels[ch];
            if (data == nullptr) {
                continue;
            }
            for (int i = 0; i < numSamples; ++i) {
                data[i] *= gain;
            }
        }
        return;
    }

    for (int i = 0; i < numSamples; ++i) {
        if (rampSamplesRemaining_ > 0) {
            currentGain_ += gainStep_;
            --rampSamplesRemaining_;
            if (rampSamplesRemaining_ == 0) {
                currentGain_ = targetGain_;
                gainStep_ = 0.0f;
            }
        }

        const float gain = currentGain_;
        for (int ch = 0; ch < numChannels; ++ch) {
            float* data = channels[ch];
            if (data != nullptr) {
                data[i] *= gain;
            }
        }
    }
}

void PassThroughEngine::updateRampTarget(bool snapImmediately) noexcept {
    targetGain_ = bypassed_ ? 1.0f : dbToLinear(outputGainDb_);
    if (snapImmediately || rampLengthSamples_ <= 1) {
        currentGain_ = targetGain_;
        gainStep_ = 0.0f;
        rampSamplesRemaining_ = 0;
        return;
    }

    rampSamplesRemaining_ = rampLengthSamples_;
    gainStep_ = (targetGain_ - currentGain_) / static_cast<float>(rampSamplesRemaining_);
}

float PassThroughEngine::dbToLinear(float gainDb) noexcept {
    return std::pow(10.0f, gainDb / 20.0f);
}

} // namespace openpickup

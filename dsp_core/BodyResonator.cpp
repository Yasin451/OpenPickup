#include "dsp_core/BodyResonator.h"

#include <algorithm>
#include <cmath>

namespace openpickup {

void BodyResonator::prepare(double sampleRate) noexcept {
    sampleRate_ = (sampleRate > 1000.0) ? sampleRate : 48000.0;
    coeffRampSamples_ = std::max(1, static_cast<int>(std::lround(sampleRate_ * 0.008)));
    reset();
    BodyParams defaultSolid;
    setParameters(defaultSolid, 0.0f, true);
}

void BodyResonator::reset() noexcept {
    for (auto& ch : chains_) {
        ch.reset();
    }
}

void BodyResonator::setParameters(const BodyParams& params, float bodyMix, bool snap) noexcept {
    const float mix = std::clamp(bodyMix, 0.0f, 1.0f);
    activeMix_ = mix;
    const int ramp = snap ? 0 : coeffRampSamples_;

    // If a solid-body pickup has no custom modes defined, still offer musical
    // semi-hollow woody chamber bloom whenever the user raises Body Resonance > 0.
    BodyParams eff = params;
    if (eff.numModes == 0 && std::abs(eff.airResonanceDb) < 0.05f && mix > 1e-4f) {
        eff.airResonanceHz = 148.0f;
        eff.airResonanceQ = 3.8f;
        eff.airResonanceDb = 3.2f;
        eff.numModes = 3;
        eff.modes[0] = { 295.0f, 3.2f, 2.4f };
        eff.modes[1] = { 680.0f, 2.8f, 1.6f };
        eff.modes[2] = { 1750.0f, 2.4f, -1.8f };
        eff.woodShelfHz = 4200.0f;
        eff.woodShelfDb = -1.6f;
    }

    const BiquadCoeffs airC = BiquadCoeffs::makePeaking(
        eff.airResonanceHz,
        eff.airResonanceQ,
        static_cast<double>(eff.airResonanceDb) * mix,
        sampleRate_);

    const BiquadCoeffs shelfC = BiquadCoeffs::makeHighShelf(
        eff.woodShelfHz,
        static_cast<double>(eff.woodShelfDb) * mix,
        sampleRate_,
        0.75);

    std::array<BiquadCoeffs, BodyParams::kMaxModes> modeCoeffs;
    for (int i = 0; i < BodyParams::kMaxModes; ++i) {
        if (i < eff.numModes) {
            const auto& m = eff.modes[static_cast<std::size_t>(i)];
            modeCoeffs[static_cast<std::size_t>(i)] = BiquadCoeffs::makePeaking(
                m.freqHz, m.q, static_cast<double>(m.gainDb) * mix, sampleRate_);
        } else {
            modeCoeffs[static_cast<std::size_t>(i)] = BiquadCoeffs::unity();
        }
    }

    for (auto& ch : chains_) {
        if (snap) {
            ch.airPeak.snapCoeffs(airC);
            ch.woodShelf.snapCoeffs(shelfC);
            for (std::size_t i = 0; i < BodyParams::kMaxModes; ++i) {
                ch.modes[i].snapCoeffs(modeCoeffs[i]);
            }
        } else {
            ch.airPeak.setTargetCoeffs(airC, ramp);
            ch.woodShelf.setTargetCoeffs(shelfC, ramp);
            for (std::size_t i = 0; i < BodyParams::kMaxModes; ++i) {
                ch.modes[i].setTargetCoeffs(modeCoeffs[i], ramp);
            }
        }
    }
}

float BodyResonator::processSample(int channel, float x) noexcept {
    const int chIdx = std::clamp(channel, 0, kMaxChannels - 1);
    auto& c = chains_[static_cast<std::size_t>(chIdx)];
    double y = c.airPeak.processSample(static_cast<double>(x));
    for (auto& m : c.modes) {
        y = m.processSample(y);
    }
    y = c.woodShelf.processSample(y);
    return static_cast<float>(y);
}

void BodyResonator::process(float* const* channels, int numChannels, int numSamples) noexcept {
    if (channels == nullptr || numChannels <= 0 || numSamples <= 0) {
        return;
    }
    const int clampedCh = std::min(numChannels, kMaxChannels);
    for (int ch = 0; ch < clampedCh; ++ch) {
        float* data = channels[ch];
        if (data == nullptr) {
            continue;
        }
        for (int i = 0; i < numSamples; ++i) {
            data[i] = processSample(ch, data[i]);
        }
    }
}

double BodyResonator::getMagnitudeDb(double freqHz) const noexcept {
    const auto& c = chains_[0];
    double db = c.airPeak.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    for (const auto& m : c.modes) {
        db += m.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    }
    db += c.woodShelf.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    return db;
}

} // namespace openpickup

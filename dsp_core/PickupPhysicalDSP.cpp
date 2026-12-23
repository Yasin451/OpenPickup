#include "dsp_core/PickupPhysicalDSP.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace openpickup {

std::pair<double, double> PickupPhysicalDSP::computeRlcResonance(
    const PickupParams& pickup,
    const CircuitParams& circuit) noexcept {
    const double potKOhm = (circuit.potKOhm > 0.0f) ? static_cast<double>(circuit.potKOhm)
                                                    : static_cast<double>(pickup.defaultPotKOhm);
    const double cablePf = (circuit.cablePf > 0.0f) ? static_cast<double>(circuit.cablePf)
                                                    : static_cast<double>(pickup.defaultCablePf);

    const double rVol = std::max(potKOhm, 50.0) * 1000.0;
    const double tone = std::clamp(static_cast<double>(circuit.virtualTone), 0.0, 1.0);
    const double toneLoadFactor = 0.25 + 0.75 * (1.0 - tone);
    const double rAmp = std::max(static_cast<double>(circuit.ampInputKOhm), 100.0) * 1000.0;
    const double rLoad = 1.0 / (1.0 / rVol + toneLoadFactor / rVol + 1.0 / rAmp);

    const double cTot = (static_cast<double>(pickup.coilCapPf) + std::max(cablePf, 50.0)) * 1e-12;
    const double lH = std::max(static_cast<double>(pickup.inductanceH), 0.3);
    const double rS = std::max(static_cast<double>(pickup.resistanceOhm), 500.0);

    const double vol = std::clamp(static_cast<double>(circuit.virtualVolume), 0.05, 1.0);
    const double volDamp = 0.35 * (1.0 - vol);

    const double dcFactor = 1.0 + rS / rLoad;
    const double w0 = std::sqrt(dcFactor / (lH * cTot));
    const double f0 = std::clamp(w0 / (2.0 * std::numbers::pi), 900.0, 9500.0);

    const double invQ = (w0 * (rS * cTot + lH / rLoad)) / dcFactor +
                        static_cast<double>(pickup.eddyDamping) + volDamp;
    const double q = std::clamp(1.0 / std::max(invQ, 0.12), 0.55, 4.5);
    return { f0, q };
}

void PickupPhysicalDSP::prepare(double sampleRate) noexcept {
    sampleRate_ = (sampleRate > 1000.0) ? sampleRate : 48000.0;
    coeffRampSamples_ = std::max(1, static_cast<int>(std::lround(sampleRate_ * 0.008)));

    aFastAttack_ = std::exp(-1.0 / std::max(sampleRate_ * 0.0025, 1.0));
    aFastRelease_ = std::exp(-1.0 / std::max(sampleRate_ * 0.022, 1.0));
    aSlowAttack_ = std::exp(-1.0 / std::max(sampleRate_ * 0.035, 1.0));
    aSlowRelease_ = std::exp(-1.0 / std::max(sampleRate_ * 0.110, 1.0));

    transientAmount_.prepare(sampleRate_, 0.010);
    magSaturation_.prepare(sampleRate_, 0.010);
    evenAsymmetry_.prepare(sampleRate_, 0.010);
    outputGainLin_.prepare(sampleRate_, 0.010);

    const BiquadCoeffs hp35 = BiquadCoeffs::makeHighPass(35.0, 0.707, sampleRate_);
    const BiquadCoeffs hp20 = BiquadCoeffs::makeHighPass(20.0, 0.707, sampleRate_);
    const BiquadCoeffs hpSplit = BiquadCoeffs::makeHighPass(1350.0, 0.707, sampleRate_);
    for (auto& c : ch_) {
        c.reset();
        c.hpf35.snapCoeffs(hp35);
        c.transientSplitHp.snapCoeffs(hpSplit);
        c.magDcBlock.snapCoeffs(hp20);
    }

    PickupParams defPickup;
    CircuitParams defCircuit;
    SourceAcousticProfile defSource;
    setParameters(defPickup, defCircuit, defSource, true);
}

void PickupPhysicalDSP::reset() noexcept {
    for (auto& c : ch_) {
        c.reset();
    }
}

void PickupPhysicalDSP::setParameters(const PickupParams& pickup,
                                      const CircuitParams& circuit,
                                      bool snap) noexcept {
    SourceAcousticProfile standalone;
    standalone.usePoleZeroRlc = false;
    setParameters(pickup, circuit, standalone, snap);
}

void PickupPhysicalDSP::setParameters(const PickupParams& pickup,
                                      const CircuitParams& circuit,
                                      const SourceAcousticProfile& source,
                                      bool snap) noexcept {
    const auto [f0, q] = computeRlcResonance(pickup, circuit);
    const int ramp = snap ? 0 : coeffRampSamples_;

    const bool useTransfer = source.usePoleZeroRlc && (source.matchAmount > 1e-4f);
    highBandTransientMode_ = useTransfer;
    const double match = useTransfer ? static_cast<double>(std::clamp(source.matchAmount, 0.0f, 1.0f)) : 0.0;

    // 1. Source-to-Target String-Sampling Position Transfer (Neck <-> Middle <-> Bridge)
    // Empirically calibrated against EGFxSet 5-position real single-coil recordings:
    //   deltaPos = targetPos - sourcePos in [-1, +1]
    //   deltaPos == 0 (e.g. Humbucker Neck -> '62 S-Neck Glass): preserves natural neck harmonics untouched!
    //   deltaPos > 0  (Neck -> Bridge): tightens low end & boosts 1.45 kHz bridge twang/bite!
    //   deltaPos < 0  (Bridge -> Neck): restores deep piano neck bass & removes bridge nasal honk!
    BiquadCoeffs cPosLow = BiquadCoeffs::unity();
    BiquadCoeffs cPosMid = BiquadCoeffs::unity();
    BiquadCoeffs cApMud = BiquadCoeffs::unity();
    BiquadCoeffs cApAir = BiquadCoeffs::unity();

    if (useTransfer) {
        const double deltaPos = std::clamp(static_cast<double>(pickup.positionNorm) - static_cast<double>(source.positionNorm), -1.0, 1.0);
        if (std::abs(deltaPos) > 0.02) {
            cPosLow = BiquadCoeffs::makeLowShelf(145.0, -3.5 * deltaPos * match, sampleRate_, 0.72);
            cPosMid = BiquadCoeffs::makePeaking(1420.0, 0.85, 4.8 * deltaPos * match, sampleRate_);
        }

        // 2. Magnetic Coil Aperture Transfer (Wide Dual-Coil Humbucker <-> Narrow Single-Coil)
        // deltaAp < 0 (Humbucker -> Single-Coil): carves 340 Hz dual-coil wooliness; RLC pole-zero supplies exact top chime!
        // deltaAp > 0 (Single-Coil -> Humbucker): adds thick dual-coil body & smooths upper aperture air!
        const double deltaAp = std::clamp(static_cast<double>(pickup.apertureWidth) - static_cast<double>(source.apertureWidth), -1.0, 1.0);
        if (std::abs(deltaAp) > 0.03) {
            cApMud = BiquadCoeffs::makePeaking(340.0, 0.78, 3.8 * deltaAp * match, sampleRate_);
            if (deltaAp > 0.03) {
                cApAir = BiquadCoeffs::makeHighShelf(3200.0, -2.0 * deltaAp * match, sampleRate_, 0.72);
            }
        }
    }

    // 3. Target Pickup Voicing + Exact Pole-Zero RLC Substitution (eliminates double-lowpassing!)
    const BiquadCoeffs cLowShelf = BiquadCoeffs::makeLowShelf(
        pickup.lowShelfHz, pickup.lowShelfDb, sampleRate_, 0.75);
    const BiquadCoeffs cMidPeak = BiquadCoeffs::makePeaking(
        pickup.midVoicingHz, pickup.midVoicingQ, pickup.midVoicingDb, sampleRate_);

    BiquadCoeffs cRlc = BiquadCoeffs::unity();
    BiquadCoeffs cGuard = BiquadCoeffs::unity();
    if (useTransfer) {
        // Interpolate smoothly from raw source RLC toward full target substitution via matchAmount
        const double effSourceF0 = static_cast<double>(source.rlcF0Hz);
        const double effSourceQ = static_cast<double>(source.rlcQ);
        const double blendedTargetF0 = effSourceF0 * std::pow(f0 / std::max(effSourceF0, 200.0), match);
        const double blendedTargetQ = effSourceQ + (q - effSourceQ) * match;
        cRlc = BiquadCoeffs::makeRlcTransfer(effSourceF0, effSourceQ, blendedTargetF0, blendedTargetQ, sampleRate_);

        // Musical ultrasonic hiss & fizz guard just above guitar upper harmonics (keeps 3.5-5.5 kHz bell chime pure!)
        const double guardHz = std::clamp(blendedTargetF0 * 1.62, 6400.0, std::min(9500.0, 0.42 * sampleRate_));
        cGuard = BiquadCoeffs::makeLowPass(guardHz, 0.707, sampleRate_);
    } else {
        // Standalone / OffDirect / Method A exact parity mode
        cRlc = BiquadCoeffs::makeLowPass(f0, q, sampleRate_);
    }

    BiquadCoeffs cComb1 = BiquadCoeffs::unity();
    BiquadCoeffs cComb2 = BiquadCoeffs::unity();
    if (std::abs(pickup.combNotchDb) > 0.05f) {
        cComb1 = BiquadCoeffs::makePeaking(pickup.combNotchHz, pickup.combNotchQ, pickup.combNotchDb, sampleRate_);
        if (std::abs(pickup.combHarmonicDb) > 0.05f &&
            static_cast<double>(pickup.combNotchHz) * 2.0 < 0.42 * sampleRate_) {
            cComb2 = BiquadCoeffs::makePeaking(
                static_cast<double>(pickup.combNotchHz) * 2.0,
                static_cast<double>(pickup.combNotchQ) * 1.15,
                pickup.combHarmonicDb,
                sampleRate_);
        }
    }

    BiquadCoeffs cTone = BiquadCoeffs::unity();
    const double tone = std::clamp(static_cast<double>(circuit.virtualTone), 0.0, 1.0);
    if (tone < 0.99) {
        const double toneFc = 420.0 * std::pow(12000.0 / 420.0, tone);
        cTone = BiquadCoeffs::makeLowPass(toneFc, 0.65, sampleRate_);
    }

    for (auto& c : ch_) {
        if (snap) {
            c.posLowShelf.snapCoeffs(cPosLow);
            c.posMidPeak.snapCoeffs(cPosMid);
            c.apertureMudPeak.snapCoeffs(cApMud);
            c.apertureAirShelf.snapCoeffs(cApAir);
            c.lowShelf.snapCoeffs(cLowShelf);
            c.midPeak.snapCoeffs(cMidPeak);
            c.rlcStage.snapCoeffs(cRlc);
            c.ultrasonicGuard.snapCoeffs(cGuard);
            c.combNotch1.snapCoeffs(cComb1);
            c.combNotch2.snapCoeffs(cComb2);
            c.toneLowPass.snapCoeffs(cTone);
        } else {
            c.posLowShelf.setTargetCoeffs(cPosLow, ramp);
            c.posMidPeak.setTargetCoeffs(cPosMid, ramp);
            c.apertureMudPeak.setTargetCoeffs(cApMud, ramp);
            c.apertureAirShelf.setTargetCoeffs(cApAir, ramp);
            c.lowShelf.setTargetCoeffs(cLowShelf, ramp);
            c.midPeak.setTargetCoeffs(cMidPeak, ramp);
            c.rlcStage.setTargetCoeffs(cRlc, ramp);
            c.ultrasonicGuard.setTargetCoeffs(cGuard, ramp);
            c.combNotch1.setTargetCoeffs(cComb1, ramp);
            c.combNotch2.setTargetCoeffs(cComb2, ramp);
            c.toneLowPass.setTargetCoeffs(cTone, ramp);
        }
    }

    // Compensate source pickup output hotness cleanly (e.g. hot Humbucker -> clean Vintage Single-Coil
    // naturally cleans up amp-sim gain stage just like swapping physical guitars!)
    const float sourceGainTrimDb = useTransfer ? (-0.65f * source.inputLevelOffsetDb * static_cast<float>(match)) : 0.0f;
    const float vol = std::clamp(circuit.virtualVolume, 0.0f, 1.0f);
    const float outLin = std::pow(10.0f, (pickup.outputLevelDb + sourceGainTrimDb) / 20.0f) * vol;

    // Boost dynamic pick-snap compensation slightly when converting wide Humbucker -> narrow Single-Coil
    float effectiveTransient = pickup.transientAmount;
    if (useTransfer) {
        const float deltaAp = pickup.apertureWidth - source.apertureWidth;
        effectiveTransient = std::clamp(effectiveTransient - 0.25f * deltaAp * static_cast<float>(match), -1.0f, 1.0f);
    }

    if (snap) {
        transientAmount_.snap(effectiveTransient);
        magSaturation_.snap(pickup.magSaturation);
        evenAsymmetry_.snap(pickup.evenAsymmetry);
        outputGainLin_.snap(outLin);
    } else {
        transientAmount_.setTarget(effectiveTransient);
        magSaturation_.setTarget(pickup.magSaturation);
        evenAsymmetry_.setTarget(pickup.evenAsymmetry);
        outputGainLin_.setTarget(outLin);
    }
}

float PickupPhysicalDSP::processSample(int channel, float x) noexcept {
    const int chIdx = std::clamp(channel, 0, kMaxChannels - 1);
    auto& c = ch_[static_cast<std::size_t>(chIdx)];

    // 1. Minimum-phase Source-to-Target Position + Aperture + RLC Substitution + Voicing + Tone cascade
    double y = c.hpf35.processSample(static_cast<double>(x));
    y = c.posLowShelf.processSample(y);
    y = c.posMidPeak.processSample(y);
    y = c.apertureMudPeak.processSample(y);
    y = c.apertureAirShelf.processSample(y);
    y = c.lowShelf.processSample(y);
    y = c.midPeak.processSample(y);
    y = c.rlcStage.processSample(y);
    y = c.ultrasonicGuard.processSample(y);
    y = c.combNotch1.processSample(y);
    y = c.combNotch2.processSample(y);
    y = c.toneLowPass.processSample(y);

    // 2. Per-sample causal dual-envelope transient shaper (noise-floor gated)
    // In v2.0 Transfer Mode: shapes the HIGH BAND (>1.35 kHz) selectively so single-coil pick spank
    // & glass chime snap cleanly (lifting hi-crest from ~15 -> 21-24) without bloating bass strings!
    const double transAmt = static_cast<double>(transientAmount_.current());
    if (highBandTransientMode_) {
        const double yHi = c.transientSplitHp.processSample(y);
        const double yLo = y - yHi;
        double yHiOut = yHi;

        if (std::abs(transAmt) > 1e-6) {
            const double v = std::abs(yHi);
            c.envFast = (v > c.envFast)
                            ? (aFastAttack_ * c.envFast + (1.0 - aFastAttack_) * v)
                            : (aFastRelease_ * c.envFast + (1.0 - aFastRelease_) * v);
            c.envSlow = (v > c.envSlow)
                            ? (aSlowAttack_ * c.envSlow + (1.0 - aSlowAttack_) * v)
                            : (aSlowRelease_ * c.envSlow + (1.0 - aSlowRelease_) * v);

            const double gate = std::clamp((c.envFast - 8.0e-4) / 3.5e-3, 0.0, 1.0);
            const double ratio = (c.envFast - c.envSlow) / (c.envSlow + 2.5e-3);
            const double delta = std::clamp(ratio, -0.5, 1.8) * gate;
            const double tGain = std::clamp(1.0 + transAmt * 0.95 * delta, 0.55, 2.15);
            yHiOut = yHi * tGain;

            // Delicate Alnico single-coil upper-harmonic glass bloom on active pick plucks (zero noise lift!)
            const double asym = static_cast<double>(evenAsymmetry_.current());
            if (transAmt > 0.12 && asym > 0.005) {
                yHiOut += (asym * 1.4 * gate) * (yHi * yHi);
            }
        }
        y = yLo + yHiOut;
    } else if (std::abs(transAmt) > 1e-6) {
        // Classic full-band mode (preserves exact Phase 1 Method A parity fixture!)
        const double v = std::abs(y);
        c.envFast = (v > c.envFast)
                        ? (aFastAttack_ * c.envFast + (1.0 - aFastAttack_) * v)
                        : (aFastRelease_ * c.envFast + (1.0 - aFastRelease_) * v);
        c.envSlow = (v > c.envSlow)
                        ? (aSlowAttack_ * c.envSlow + (1.0 - aSlowAttack_) * v)
                        : (aSlowRelease_ * c.envSlow + (1.0 - aSlowRelease_) * v);

        const double gate = std::clamp((c.envFast - 1.8e-3) / 6.0e-3, 0.0, 1.0);
        const double ratio = (c.envFast - c.envSlow) / (c.envSlow + 4.0e-3);
        const double delta = std::clamp(ratio, -0.5, 1.5) * gate;
        const double tGain = std::clamp(1.0 + transAmt * 0.55 * delta, 0.65, 1.65);
        y *= tGain;
    }

    // 3. Subtle pole-piece magnetic flux nonlinearity (0 dB noise lift at small signals)
    const double sat = static_cast<double>(magSaturation_.current());
    const double asym = static_cast<double>(evenAsymmetry_.current());
    if (sat > 1e-5 || std::abs(asym) > 1e-5) {
        const double drive = 1.0 + 3.2 * sat;
        const double yIn = y;
        y = std::tanh(drive * yIn) / drive;
        if (std::abs(asym) > 1e-5) {
            y += asym * (yIn * yIn);
            y = c.magDcBlock.processSample(y);
        }
    }

    // 4. Relative pickup output level + virtual guitar volume
    y *= static_cast<double>(outputGainLin_.current());
    return static_cast<float>(y);
}

void PickupPhysicalDSP::process(float* const* channels, int numChannels, int numSamples) noexcept {
    if (channels == nullptr || numChannels <= 0 || numSamples <= 0) {
        return;
    }
    const int clampedCh = std::min(numChannels, kMaxChannels);
    for (int i = 0; i < numSamples; ++i) {
        (void)transientAmount_.next();
        (void)magSaturation_.next();
        (void)evenAsymmetry_.next();
        (void)outputGainLin_.next();

        for (int ch = 0; ch < clampedCh; ++ch) {
            float* data = channels[ch];
            if (data != nullptr) {
                data[i] = processSample(ch, data[i]);
            }
        }
    }
}

double PickupPhysicalDSP::getSourceTransferMagnitudeDb(double freqHz) const noexcept {
    const auto& c = ch_[0];
    double db = c.posLowShelf.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    db += c.posMidPeak.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    db += c.apertureMudPeak.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    db += c.apertureAirShelf.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    return db;
}

double PickupPhysicalDSP::getMagnitudeDb(double freqHz) const noexcept {
    const auto& c = ch_[0];
    double db = c.hpf35.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    db += c.posLowShelf.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    db += c.posMidPeak.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    db += c.apertureMudPeak.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    db += c.apertureAirShelf.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    db += c.lowShelf.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    db += c.midPeak.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    db += c.rlcStage.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    db += c.ultrasonicGuard.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    db += c.combNotch1.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    db += c.combNotch2.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    db += c.toneLowPass.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    return db;
}

} // namespace openpickup

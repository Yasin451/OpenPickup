#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace openpickup {

struct BiquadCoeffs {
    double b0 = 1.0;
    double b1 = 0.0;
    double b2 = 0.0;
    double a1 = 0.0;
    double a2 = 0.0;

    [[nodiscard]] static constexpr BiquadCoeffs unity() noexcept {
        return { 1.0, 0.0, 0.0, 0.0, 0.0 };
    }

    [[nodiscard]] static double clampFreq(double freqHz, double sampleRate) noexcept {
        const double sr = (sampleRate > 1000.0) ? sampleRate : 48000.0;
        return std::clamp(freqHz, 15.0, 0.45 * sr);
    }

    [[nodiscard]] static BiquadCoeffs makeLowPass(double freqHz, double q, double sampleRate) noexcept {
        const double f0 = clampFreq(freqHz, sampleRate);
        const double safeQ = std::max(q, 0.1);
        const double w0 = 2.0 * std::numbers::pi * f0 / sampleRate;
        const double cosW0 = std::cos(w0);
        const double alpha = std::sin(w0) / (2.0 * safeQ);

        const double b0 = (1.0 - cosW0) * 0.5;
        const double b1 = 1.0 - cosW0;
        const double b2 = (1.0 - cosW0) * 0.5;
        const double a0 = 1.0 + alpha;
        const double a1 = -2.0 * cosW0;
        const double a2 = 1.0 - alpha;
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }

    [[nodiscard]] static BiquadCoeffs makeHighPass(double freqHz, double q, double sampleRate) noexcept {
        const double f0 = clampFreq(freqHz, sampleRate);
        const double safeQ = std::max(q, 0.1);
        const double w0 = 2.0 * std::numbers::pi * f0 / sampleRate;
        const double cosW0 = std::cos(w0);
        const double alpha = std::sin(w0) / (2.0 * safeQ);

        const double b0 = (1.0 + cosW0) * 0.5;
        const double b1 = -(1.0 + cosW0);
        const double b2 = (1.0 + cosW0) * 0.5;
        const double a0 = 1.0 + alpha;
        const double a1 = -2.0 * cosW0;
        const double a2 = 1.0 - alpha;
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }

    [[nodiscard]] static BiquadCoeffs makePeaking(double freqHz, double q, double gainDb, double sampleRate) noexcept {
        const double f0 = clampFreq(freqHz, sampleRate);
        const double safeQ = std::max(q, 0.15);
        const double A = std::pow(10.0, gainDb / 40.0);
        const double w0 = 2.0 * std::numbers::pi * f0 / sampleRate;
        const double cosW0 = std::cos(w0);
        const double alpha = std::sin(w0) / (2.0 * safeQ);

        const double b0 = 1.0 + alpha * A;
        const double b1 = -2.0 * cosW0;
        const double b2 = 1.0 - alpha * A;
        const double a0 = 1.0 + alpha / A;
        const double a1 = -2.0 * cosW0;
        const double a2 = 1.0 - alpha / A;
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }

    [[nodiscard]] static BiquadCoeffs makeLowShelf(double freqHz, double gainDb, double sampleRate, double slope = 0.707) noexcept {
        const double f0 = clampFreq(freqHz, sampleRate);
        const double A = std::pow(10.0, gainDb / 40.0);
        const double w0 = 2.0 * std::numbers::pi * f0 / sampleRate;
        const double cosW0 = std::cos(w0);
        const double sinW0 = std::sin(w0);
        const double safeSlope = std::clamp(slope, 0.1, 2.0);
        const double rad = std::max((A + 1.0 / A) * (1.0 / safeSlope - 1.0) + 2.0, 1e-6);
        const double alpha = (sinW0 * 0.5) * std::sqrt(rad);
        const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;

        const double b0 = A * ((A + 1.0) - (A - 1.0) * cosW0 + twoSqrtAAlpha);
        const double b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cosW0);
        const double b2 = A * ((A + 1.0) - (A - 1.0) * cosW0 - twoSqrtAAlpha);
        const double a0 = (A + 1.0) + (A - 1.0) * cosW0 + twoSqrtAAlpha;
        const double a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cosW0);
        const double a2 = (A + 1.0) + (A - 1.0) * cosW0 - twoSqrtAAlpha;
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }

    [[nodiscard]] static BiquadCoeffs makeHighShelf(double freqHz, double gainDb, double sampleRate, double slope = 0.707) noexcept {
        const double f0 = clampFreq(freqHz, sampleRate);
        const double A = std::pow(10.0, gainDb / 40.0);
        const double w0 = 2.0 * std::numbers::pi * f0 / sampleRate;
        const double cosW0 = std::cos(w0);
        const double sinW0 = std::sin(w0);
        const double safeSlope = std::clamp(slope, 0.1, 2.0);
        const double rad = std::max((A + 1.0 / A) * (1.0 / safeSlope - 1.0) + 2.0, 1e-6);
        const double alpha = (sinW0 * 0.5) * std::sqrt(rad);
        const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;

        const double b0 = A * ((A + 1.0) + (A - 1.0) * cosW0 + twoSqrtAAlpha);
        const double b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cosW0);
        const double b2 = A * ((A + 1.0) + (A - 1.0) * cosW0 - twoSqrtAAlpha);
        const double a0 = (A + 1.0) - (A - 1.0) * cosW0 + twoSqrtAAlpha;
        const double a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cosW0);
        const double a2 = (A + 1.0) - (A - 1.0) * cosW0 - twoSqrtAAlpha;
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }

    /**
     * Exact minimum-phase bilinear pole-zero RLC substitution filter:
     *   H(s) = (w_t / w_s)^2 * (s^2 + (w_s / Q_s) s + w_s^2) / (s^2 + (w_t / Q_t) s + w_t^2)
     *
     * Cancels the source pickup's RLC resonance and -12 dB/oct roll-off and replaces it
     * with the target pickup's exact RLC resonance without double-lowpassing.
     * Guaranteed unity DC gain (0.0 dB) and identity (1.0) when source == target.
     */
    [[nodiscard]] static BiquadCoeffs makeRlcTransfer(double sourceF0Hz,
                                                      double sourceQ,
                                                      double targetF0Hz,
                                                      double targetQ,
                                                      double sampleRate) noexcept {
        const double sr = (sampleRate > 1000.0) ? sampleRate : 48000.0;
        const double ft = std::clamp(targetF0Hz, 400.0, 0.42 * sr);
        // Prevent extreme ultrasonic shelf amplification (> ~14.8 dB) for ultra-dark -> piezo jumps
        const double minSafeFs = std::max(400.0, ft / 2.35);
        const double fs = std::clamp(sourceF0Hz, minSafeFs, 0.42 * sr);
        const double qs = std::clamp(sourceQ, 0.45, 4.5);
        const double qt = std::clamp(targetQ, 0.45, 4.5);

        const double ks = std::tan(std::numbers::pi * fs / sr);
        const double kt = std::tan(std::numbers::pi * ft / sr);
        const double ks2 = ks * ks;
        const double kt2 = kt * kt;

        const double b0 = (1.0 + ks / qs + ks2) / ks2;
        const double b1 = (2.0 * (ks2 - 1.0)) / ks2;
        const double b2 = (1.0 - ks / qs + ks2) / ks2;

        const double a0 = (1.0 + kt / qt + kt2) / kt2;
        const double a1 = (2.0 * (kt2 - 1.0)) / kt2;
        const double a2 = (1.0 - kt / qt + kt2) / kt2;

        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }

    /**
     * Exact analytical magnitude squared |H(e^{j w})|^2 at freqHz.
     */
    [[nodiscard]] double magnitudeSquared(double freqHz, double sampleRate) const noexcept {
        const double w = 2.0 * std::numbers::pi * freqHz / sampleRate;
        const double cosW = std::cos(w);
        const double cos2W = std::cos(2.0 * w);
        const double sinW = std::sin(w);
        const double sin2W = std::sin(2.0 * w);

        const double numRe = b0 + b1 * cosW + b2 * cos2W;
        const double numIm = -(b1 * sinW + b2 * sin2W);
        const double denRe = 1.0 + a1 * cosW + a2 * cos2W;
        const double denIm = -(a1 * sinW + a2 * sin2W);

        const double numMag2 = numRe * numRe + numIm * numIm;
        const double denMag2 = std::max(denRe * denRe + denIm * denIm, 1e-18);
        return numMag2 / denMag2;
    }

    [[nodiscard]] double magnitudeDb(double freqHz, double sampleRate) const noexcept {
        return 10.0 * std::log10(std::max(magnitudeSquared(freqHz, sampleRate), 1e-18));
    }
};

/**
 * Double-precision Transposed Direct Form II biquad with optional zipper-free
 * per-sample coefficient interpolation. Zero allocations, 0-sample latency.
 */
class BiquadFilter {
public:
    void reset() noexcept {
        z1_ = 0.0;
        z2_ = 0.0;
    }

    void snapCoeffs(const BiquadCoeffs& c) noexcept {
        cur_ = c;
        tgt_ = c;
        step_ = {};
        rampRemaining_ = 0;
    }

    void setTargetCoeffs(const BiquadCoeffs& c, int rampSamples) noexcept {
        tgt_ = c;
        if (rampSamples <= 1) {
            snapCoeffs(c);
            return;
        }
        const double inv = 1.0 / static_cast<double>(rampSamples);
        step_.b0 = (tgt_.b0 - cur_.b0) * inv;
        step_.b1 = (tgt_.b1 - cur_.b1) * inv;
        step_.b2 = (tgt_.b2 - cur_.b2) * inv;
        step_.a1 = (tgt_.a1 - cur_.a1) * inv;
        step_.a2 = (tgt_.a2 - cur_.a2) * inv;
        rampRemaining_ = rampSamples;
    }

    [[nodiscard]] inline double processSample(double x) noexcept {
        if (rampRemaining_ > 0) {
            cur_.b0 += step_.b0;
            cur_.b1 += step_.b1;
            cur_.b2 += step_.b2;
            cur_.a1 += step_.a1;
            cur_.a2 += step_.a2;
            if (--rampRemaining_ == 0) {
                cur_ = tgt_;
            }
        }
        const double y = cur_.b0 * x + z1_;
        z1_ = cur_.b1 * x - cur_.a1 * y + z2_;
        z2_ = cur_.b2 * x - cur_.a2 * y;
        return y;
    }

    [[nodiscard]] const BiquadCoeffs& targetCoeffs() const noexcept { return tgt_; }

private:
    BiquadCoeffs cur_ = BiquadCoeffs::unity();
    BiquadCoeffs tgt_ = BiquadCoeffs::unity();
    BiquadCoeffs step_ = {};
    int rampRemaining_ = 0;
    double z1_ = 0.0;
    double z2_ = 0.0;
};

} // namespace openpickup

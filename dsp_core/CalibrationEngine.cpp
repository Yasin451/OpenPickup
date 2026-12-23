#include "dsp_core/CalibrationEngine.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace openpickup {

namespace {

constexpr std::array<double, CalibrationEngine::kNumBands> kBandHz{
    120.0, 280.0, 650.0, 1450.0, 2900.0, 5200.0
};
constexpr std::array<double, CalibrationEngine::kNumBands> kBandQ{
    0.80, 0.90, 0.95, 1.05, 1.15, 1.10
};
constexpr std::array<double, CalibrationEngine::kNumBands> kBandMaxDb{
    4.0, 4.5, 6.0, 7.0, 10.0, 10.5
};

constexpr std::size_t kNumRefFreqs = 14;
constexpr std::array<double, kNumRefFreqs> kRefFreqs{
    80.0, 110.0, 160.0, 230.0, 330.0, 480.0, 700.0,
    1000.0, 1450.0, 2100.0, 3000.0, 4300.0, 6200.0, 8500.0
};
constexpr std::array<double, kNumRefFreqs> kRefLtasDb{
    -9.2, -9.0, -6.8, 5.5, 2.3, -0.5, -6.8,
    -12.6, -19.2, -22.5, -28.5, -37.8, -50.5, -58.5
};

constexpr double kReferenceRmsDbfs = -22.0;

// Self-contained iterative radix-2 Cooley-Tukey FFT (background thread only)
void fftInPlace(std::vector<std::complex<double>>& a) {
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(a[i], a[j]);
        }
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * std::numbers::pi / static_cast<double>(len);
        const std::complex<double> wlen(std::cos(ang), std::sin(ang));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0, 0.0);
            for (std::size_t j = 0; j < len / 2; ++j) {
                const auto u = a[i + j];
                const auto v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}

double evalNeutralizerCurveDb(const std::array<double, 6>& gains, double freqHz, double sr) {
    double db = BiquadCoeffs::makeHighPass(32.0, 0.707, sr).magnitudeDb(freqHz, sr);
    for (std::size_t b = 0; b < 6; ++b) {
        if (b == 0) {
            db += BiquadCoeffs::makeLowShelf(kBandHz[b], gains[b], sr, 0.75).magnitudeDb(freqHz, sr);
        } else if (b == 5) {
            db += BiquadCoeffs::makeHighShelf(kBandHz[b], gains[b], sr, 0.75).magnitudeDb(freqHz, sr);
        } else {
            db += BiquadCoeffs::makePeaking(kBandHz[b], kBandQ[b], gains[b], sr).magnitudeDb(freqHz, sr);
        }
    }
    return db;
}

// Simple Gaussian elimination for small 6x6 normal equations (Levenberg-Marquardt step)
bool solveLinear6x6(std::array<std::array<double, 6>, 6> A,
                    std::array<double, 6> b,
                    std::array<double, 6>& x) {
    for (int col = 0; col < 6; ++col) {
        int pivot = col;
        double maxAbs = std::abs(A[col][col]);
        for (int row = col + 1; row < 6; ++row) {
            if (std::abs(A[row][col]) > maxAbs) {
                maxAbs = std::abs(A[row][col]);
                pivot = row;
            }
        }
        if (maxAbs < 1e-12) {
            return false;
        }
        if (pivot != col) {
            std::swap(A[col], A[pivot]);
            std::swap(b[col], b[pivot]);
        }
        const double invDiag = 1.0 / A[col][col];
        for (int row = col + 1; row < 6; ++row) {
            const double factor = A[row][col] * invDiag;
            for (int k = col; k < 6; ++k) {
                A[row][k] -= factor * A[col][k];
            }
            b[row] -= factor * b[col];
        }
    }
    for (int row = 5; row >= 0; --row) {
        double sum = b[row];
        for (int k = row + 1; k < 6; ++k) {
            sum -= A[row][k] * x[k];
        }
        x[row] = sum / A[row][row];
    }
    return true;
}

std::array<double, 6> fitBandsLevenbergMarquardt(const std::array<double, kNumRefFreqs>& targetCorr,
                                                  double sr) {
    std::array<double, kNumRefFreqs> weights{};
    for (std::size_t i = 0; i < kNumRefFreqs; ++i) {
        const double f = kRefFreqs[i];
        weights[i] = 1.0;
        if (f >= 200.0 && f <= 5200.0) weights[i] = 1.6;
        else if (f < 140.0) weights[i] = 0.5;
        else if (f > 6500.0) weights[i] = 0.6;
    }

    std::array<double, 6> g{};
    constexpr int kTotalRes = static_cast<int>(kNumRefFreqs) + 5; // 14 freq + 5 smooth diffs

    auto computeResiduals = [&](const std::array<double, 6>& gains) {
        std::array<double, kTotalRes> r{};
        for (std::size_t i = 0; i < kNumRefFreqs; ++i) {
            r[i] = weights[i] * (evalNeutralizerCurveDb(gains, kRefFreqs[i], sr) - targetCorr[i]);
        }
        for (int i = 0; i < 5; ++i) {
            r[kNumRefFreqs + static_cast<std::size_t>(i)] = 0.35 * (gains[static_cast<std::size_t>(i + 1)] - gains[static_cast<std::size_t>(i)]);
        }
        return r;
    };

    double lambda = 1e-2;
    for (int iter = 0; iter < 24; ++iter) {
        const auto r0 = computeResiduals(g);
        double cost0 = 0.0;
        for (double v : r0) cost0 += v * v;

        // Numerical Jacobian [kTotalRes x 6]
        std::array<std::array<double, 6>, kTotalRes> J{};
        constexpr double eps = 1e-3;
        for (int j = 0; j < 6; ++j) {
            auto gp = g;
            gp[static_cast<std::size_t>(j)] += eps;
            const auto rp = computeResiduals(gp);
            for (int i = 0; i < kTotalRes; ++i) {
                J[static_cast<std::size_t>(i)][static_cast<std::size_t>(j)] =
                    (rp[static_cast<std::size_t>(i)] - r0[static_cast<std::size_t>(i)]) / eps;
            }
        }

        std::array<std::array<double, 6>, 6> JTJ{};
        std::array<double, 6> JTr{};
        for (int r = 0; r < 6; ++r) {
            for (int c = 0; c < 6; ++c) {
                double s = 0.0;
                for (int i = 0; i < kTotalRes; ++i) {
                    s += J[static_cast<std::size_t>(i)][static_cast<std::size_t>(r)] *
                         J[static_cast<std::size_t>(i)][static_cast<std::size_t>(c)];
                }
                JTJ[static_cast<std::size_t>(r)][static_cast<std::size_t>(c)] = s;
            }
            JTJ[static_cast<std::size_t>(r)][static_cast<std::size_t>(r)] += lambda;
            double srVal = 0.0;
            for (int i = 0; i < kTotalRes; ++i) {
                srVal -= J[static_cast<std::size_t>(i)][static_cast<std::size_t>(r)] * r0[static_cast<std::size_t>(i)];
            }
            JTr[static_cast<std::size_t>(r)] = srVal;
        }

        std::array<double, 6> delta{};
        if (!solveLinear6x6(JTJ, JTr, delta)) {
            lambda *= 10.0;
            continue;
        }

        std::array<double, 6> gNew{};
        for (std::size_t j = 0; j < 6; ++j) {
            gNew[j] = std::clamp(g[j] + delta[j], -kBandMaxDb[j], kBandMaxDb[j]);
        }
        const auto rNew = computeResiduals(gNew);
        double costNew = 0.0;
        for (double v : rNew) costNew += v * v;

        if (costNew < cost0) {
            g = gNew;
            lambda = std::max(lambda * 0.5, 1e-5);
            if (cost0 - costNew < 1e-5) {
                break;
            }
        } else {
            lambda = std::min(lambda * 5.0, 1e4);
        }
    }
    return g;
}

} // namespace

CalibrationProfileData CalibrationEngine::getPresetProfile(SourceMode mode) {
    CalibrationProfileData p;
    p.isValid = true;
    switch (mode) {
        case SourceMode::DefaultTransparent:
            p.name = "Default (Transparent)";
            p.bandGainsDb = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
            p.gainCompensationDb = 0.0f;
            break;
        case SourceMode::GenericHumbuckerBridge:
            // Analytically inverse-RLC fitted in export_opm.py
            p.name = "Generic Humbucker (Bridge)";
            p.bandGainsDb = { -1.287f, -0.424f, -0.890f, -2.271f, -1.035f, 4.336f };
            p.gainCompensationDb = -1.2f;
            p.estimatedF0Hz = 2550.0f;
            p.estimatedQ = 1.65f;
            break;
        case SourceMode::GenericHumbuckerNeck:
            p.name = "Generic Humbucker (Neck)";
            p.bandGainsDb = { -2.464f, -1.283f, -0.774f, -3.058f, 2.057f, 6.415f };
            p.gainCompensationDb = -0.8f;
            p.estimatedF0Hz = 2150.0f;
            p.estimatedQ = 1.45f;
            break;
        case SourceMode::GenericSingleCoil:
            p.name = "Generic S-Style Single-Coil";
            p.bandGainsDb = { 1.879f, 0.443f, 0.913f, 1.118f, -3.241f, -5.658f };
            p.gainCompensationDb = 1.8f;
            p.estimatedF0Hz = 4350.0f;
            p.estimatedQ = 2.10f;
            break;
        case SourceMode::GenericSingleCoilBright:
            p.name = "Generic Bright Single-Coil";
            p.bandGainsDb = { 2.450f, 0.850f, 1.350f, 0.650f, -3.950f, -6.400f };
            p.gainCompensationDb = 2.0f;
            p.estimatedF0Hz = 4900.0f;
            p.estimatedQ = 2.35f;
            break;
        case SourceMode::GenericP90:
            p.name = "Generic P90 Soapbar";
            p.bandGainsDb = { -0.656f, -0.108f, -1.365f, -1.642f, -3.173f, 2.127f };
            p.gainCompensationDb = -0.5f;
            p.estimatedF0Hz = 2950.0f;
            p.estimatedQ = 1.85f;
            break;
        case SourceMode::CustomCalibrated:
            p.name = "Custom Calibrated";
            p.bandGainsDb = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
            p.gainCompensationDb = 0.0f;
            break;
        case SourceMode::OffDirect:
        default:
            p.name = "Off / Direct";
            p.bandGainsDb = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
            p.gainCompensationDb = 0.0f;
            break;
    }
    return p;
}

SourceAcousticProfile CalibrationEngine::getActiveSourceProfile(SourceMode mode,
                                                                SourcePosition position,
                                                                float sourceMatch) const noexcept {
    SourceAcousticProfile sp;
    const float match = std::clamp(sourceMatch, 0.0f, 1.0f);
    if (mode == SourceMode::OffDirect || match <= 1e-5f) {
        sp.usePoleZeroRlc = false;
        sp.matchAmount = 0.0f;
        return sp;
    }

    auto posToNorm = [](SourcePosition p) noexcept -> float {
        switch (p) {
            case SourcePosition::Neck:   return 0.0f;
            case SourcePosition::Middle: return 0.5f;
            case SourcePosition::Bridge: return 1.0f;
            default:                     return 0.5f;
        }
    };

    sp.usePoleZeroRlc = true;
    sp.positionNorm = posToNorm(position);
    sp.matchAmount = match;

    switch (mode) {
        case SourceMode::DefaultTransparent:
            // Zero-setup balanced reference: avoids double-lowpassing out of the box
            // so target pickups immediately sound crisp and authentic without calibration.
            sp.rlcF0Hz = 3050.0f;
            sp.rlcQ = 1.50f;
            sp.positionNorm = posToNorm(position);
            sp.apertureWidth = 0.45f;
            sp.inputLevelOffsetDb = 0.0f;
            sp.matchAmount = 0.80f * match;
            break;

        case SourceMode::GenericHumbuckerBridge:
            // Main "Humbucker" mode honoring explicit SourcePosition (Neck / Mid / Bridge)
            sp.apertureWidth = (position == SourcePosition::Middle) ? 0.90f : 1.00f;
            if (position == SourcePosition::Neck) {
                sp.rlcF0Hz = 2350.0f;
                sp.rlcQ = 1.48f;
                sp.inputLevelOffsetDb = 2.2f;
            } else if (position == SourcePosition::Middle) {
                sp.rlcF0Hz = 2620.0f;
                sp.rlcQ = 1.54f;
                sp.inputLevelOffsetDb = 1.6f;
            } else {
                sp.rlcF0Hz = 2580.0f;
                sp.rlcQ = 1.65f;
                sp.inputLevelOffsetDb = 3.2f;
            }
            break;

        case SourceMode::GenericHumbuckerNeck:
            sp.positionNorm = 0.0f;
            sp.rlcF0Hz = 2350.0f;
            sp.rlcQ = 1.48f;
            sp.apertureWidth = 1.00f;
            sp.inputLevelOffsetDb = 2.2f;
            break;

        case SourceMode::GenericSingleCoil:
            // Main "Single" mode honoring explicit SourcePosition (Neck / Mid / Bridge)
            sp.apertureWidth = 0.05f;
            if (position == SourcePosition::Neck) {
                sp.rlcF0Hz = 4080.0f;
                sp.rlcQ = 2.35f;
                sp.inputLevelOffsetDb = -1.2f;
            } else if (position == SourcePosition::Middle) {
                sp.rlcF0Hz = 4150.0f;
                sp.rlcQ = 2.22f;
                sp.inputLevelOffsetDb = -1.0f;
            } else {
                sp.rlcF0Hz = 4420.0f;
                sp.rlcQ = 2.40f;
                sp.inputLevelOffsetDb = -0.4f;
            }
            break;

        case SourceMode::GenericSingleCoilBright:
            sp.positionNorm = 1.0f;
            sp.rlcF0Hz = 4550.0f;
            sp.rlcQ = 2.45f;
            sp.apertureWidth = 0.05f;
            sp.inputLevelOffsetDb = -0.4f;
            break;

        case SourceMode::GenericP90:
            sp.apertureWidth = 0.48f;
            if (position == SourcePosition::Neck) {
                sp.rlcF0Hz = 2720.0f;
                sp.rlcQ = 1.68f;
                sp.inputLevelOffsetDb = 1.0f;
            } else if (position == SourcePosition::Middle) {
                sp.rlcF0Hz = 2920.0f;
                sp.rlcQ = 1.78f;
                sp.inputLevelOffsetDb = 1.2f;
            } else {
                sp.rlcF0Hz = 3120.0f;
                sp.rlcQ = 1.92f;
                sp.inputLevelOffsetDb = 1.8f;
            }
            break;

        case SourceMode::CustomCalibrated: {
            // Custom 6-band neutralizer flattens source guitar to our neutral reference LTAS;
            // PickupPhysicalDSP then performs clean pole-zero replacement from that neutral baseline.
            sp.rlcF0Hz = 3150.0f;
            sp.rlcQ = 1.50f;
            sp.positionNorm = posToNorm(position);
            sp.apertureWidth = 0.45f;
            sp.inputLevelOffsetDb = 0.0f; // already RMS-normalized by CalibrationEngine
            break;
        }

        case SourceMode::OffDirect:
        default:
            sp.usePoleZeroRlc = false;
            sp.matchAmount = 0.0f;
            break;
    }

    return sp;
}

void CalibrationEngine::prepare(double sampleRate) noexcept {
    sampleRate_ = (sampleRate > 1000.0) ? sampleRate : 48000.0;
    coeffRampSamples_ = std::max(1, static_cast<int>(std::lround(sampleRate_ * 0.010)));
    captureTargetSamples_ = static_cast<std::size_t>(std::lround(sampleRate_ * kCaptureDurationSec));

    // Pre-allocate capture buffer off the audio thread
    try {
        captureBuffer_.assign(captureTargetSamples_, 0.0f);
    } catch (...) {
        captureTargetSamples_ = 0;
    }
    captureWritePos_.store(0, std::memory_order_relaxed);
    capturing_.store(false, std::memory_order_relaxed);
    captureComplete_.store(false, std::memory_order_relaxed);

    gainCompLin_.prepare(sampleRate_, 0.012);
    gainCompLin_.snap(1.0f);

    const BiquadCoeffs hp32 = BiquadCoeffs::makeHighPass(32.0, 0.707, sampleRate_);
    for (auto& c : chains_) {
        c.reset();
        c.hpf32.snapCoeffs(hp32);
    }

    filtersDirty_ = true;
    rebuildNeutralizerFilters(true);
}

void CalibrationEngine::reset() noexcept {
    for (auto& c : chains_) {
        c.reset();
    }
}

void CalibrationEngine::startCalibrationCapture() noexcept {
    if (captureBuffer_.empty()) {
        return;
    }
    captureWritePos_.store(0, std::memory_order_relaxed);
    captureComplete_.store(false, std::memory_order_release);
    capturing_.store(true, std::memory_order_release);
}

void CalibrationEngine::cancelCalibrationCapture() noexcept {
    capturing_.store(false, std::memory_order_release);
    captureComplete_.store(false, std::memory_order_release);
    captureWritePos_.store(0, std::memory_order_relaxed);
}

float CalibrationEngine::getCaptureProgress() const noexcept {
    if (captureTargetSamples_ == 0) {
        return 0.0f;
    }
    const std::size_t pos = captureWritePos_.load(std::memory_order_acquire);
    return std::clamp(static_cast<float>(pos) / static_cast<float>(captureTargetSamples_), 0.0f, 1.0f);
}

int CalibrationEngine::getCaptureStep() const noexcept {
    const float p = getCaptureProgress();
    if (p < 0.30f) return 0; // 0-3 s: Open strings
    if (p < 0.70f) return 1; // 3-7 s: 12th-fret single notes
    return 2;                // 7-10 s: Full chords
}

void CalibrationEngine::pushCaptureSamples(const float* const* channels,
                                           int numChannels,
                                           int numSamples) noexcept {
    if (!capturing_.load(std::memory_order_acquire) || channels == nullptr || numChannels <= 0 || numSamples <= 0) {
        return;
    }

    std::size_t pos = captureWritePos_.load(std::memory_order_relaxed);
    const std::size_t cap = captureBuffer_.size();
    const int nCh = std::min(numChannels, kMaxChannels);

    for (int i = 0; i < numSamples && pos < cap; ++i) {
        float mono = 0.0f;
        for (int ch = 0; ch < nCh; ++ch) {
            if (channels[ch] != nullptr) {
                mono += channels[ch][i];
            }
        }
        captureBuffer_[pos++] = mono / static_cast<float>(nCh);
    }

    captureWritePos_.store(pos, std::memory_order_release);
    if (pos >= cap) {
        capturing_.store(false, std::memory_order_release);
        captureComplete_.store(true, std::memory_order_release);
    }
}

CalibrationProfileData CalibrationEngine::analyzeBufferOffline(
    const float* monoSamples,
    std::size_t numSamples,
    double sampleRate,
    const std::string& profileName) {
    CalibrationProfileData result;
    result.name = profileName;
    result.isValid = false;

    if (monoSamples == nullptr || numSamples < 2048 || sampleRate < 8000.0) {
        return result;
    }

    // 1. Level-invariant relative RMS gate (40 ms frames, 20 ms hop)
    const std::size_t frameLen = std::max<std::size_t>(256, static_cast<std::size_t>(sampleRate * 0.04));
    const std::size_t hop = frameLen / 2;
    const std::size_t nFrames = (numSamples > frameLen) ? ((numSamples - frameLen) / hop) : 0;
    if (nFrames == 0) {
        return result;
    }

    std::vector<double> frameRms(nFrames, 0.0);
    for (std::size_t f = 0; f < nFrames; ++f) {
        double sumSq = 0.0;
        const std::size_t start = f * hop;
        for (std::size_t i = 0; i < frameLen; ++i) {
            const double v = static_cast<double>(monoSamples[start + i]);
            sumSq += v * v;
        }
        frameRms[f] = std::sqrt(sumSq / static_cast<double>(frameLen) + 1e-18);
    }

    auto sortedRms = frameRms;
    const std::size_t p95Idx = std::min(nFrames - 1, static_cast<std::size_t>(0.95 * static_cast<double>(nFrames)));
    std::nth_element(sortedRms.begin(), sortedRms.begin() + static_cast<std::ptrdiff_t>(p95Idx), sortedRms.end());
    const double topRms = sortedRms[p95Idx];
    const double absFloor = std::pow(10.0, -65.0 / 20.0);
    const double thresh = std::max(topRms * std::pow(10.0, -28.0 / 20.0), absFloor);

    std::vector<double> active;
    active.reserve(numSamples);
    for (std::size_t f = 0; f < nFrames; ++f) {
        if (frameRms[f] >= thresh) {
            const std::size_t start = f * hop;
            for (std::size_t i = 0; i < hop && (start + i) < numSamples; ++i) {
                active.push_back(static_cast<double>(monoSamples[start + i]));
            }
        }
    }
    if (active.size() < 4096) {
        active.assign(monoSamples, monoSamples + std::min<std::size_t>(numSamples, 65536));
    }

    // 2. Welch PSD with 4096-point Hann window, 50% overlap
    constexpr std::size_t kFftSize = 4096;
    constexpr std::size_t kHalf = kFftSize / 2 + 1;
    std::vector<double> hann(kFftSize);
    for (std::size_t i = 0; i < kFftSize; ++i) {
        hann[i] = 0.5 * (1.0 - std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(kFftSize)));
    }

    std::vector<double> psd(kHalf, 0.0);
    std::vector<std::complex<double>> buf(kFftSize);
    std::size_t segments = 0;
    for (std::size_t start = 0; start + kFftSize <= active.size(); start += kFftSize / 2) {
        for (std::size_t i = 0; i < kFftSize; ++i) {
            buf[i] = { active[start + i] * hann[i], 0.0 };
        }
        fftInPlace(buf);
        for (std::size_t k = 0; k < kHalf; ++k) {
            psd[k] += std::norm(buf[k]);
        }
        ++segments;
    }
    if (segments == 0) {
        return result;
    }
    for (double& p : psd) {
        p /= static_cast<double>(segments);
    }

    // 3. 1/3-octave LTAS smoothing across kRefFreqs
    const double binHz = sampleRate / static_cast<double>(kFftSize);
    const double halfBw = std::pow(2.0, 1.0 / 6.0);
    std::array<double, kNumRefFreqs> measLtas{};
    for (std::size_t idx = 0; idx < kNumRefFreqs; ++idx) {
        const double fc = kRefFreqs[idx];
        const std::size_t bLo = std::max<std::size_t>(1, static_cast<std::size_t>(std::floor((fc / halfBw) / binHz)));
        const std::size_t bHi = std::min<std::size_t>(kHalf - 1, static_cast<std::size_t>(std::ceil((fc * halfBw) / binHz)));
        double sumP = 0.0;
        std::size_t count = 0;
        for (std::size_t b = bLo; b <= bHi; ++b) {
            sumP += psd[b];
            ++count;
        }
        measLtas[idx] = 10.0 * std::log10(std::max(sumP / static_cast<double>(std::max<std::size_t>(count, 1)), 1e-18));
    }

    // Anchor at 230-700 Hz mean
    auto anchorMean = [](const std::array<double, kNumRefFreqs>& v) {
        double s = 0.0;
        int n = 0;
        for (std::size_t i = 0; i < kNumRefFreqs; ++i) {
            if (kRefFreqs[i] >= 230.0 && kRefFreqs[i] <= 700.0) {
                s += v[i];
                ++n;
            }
        }
        return s / static_cast<double>(std::max(n, 1));
    };

    const double measAnchor = anchorMean(measLtas);
    const double refAnchor = anchorMean(kRefLtasDb);
    std::array<double, kNumRefFreqs> excessDb{};
    std::array<double, kNumRefFreqs> targetCorrDb{};
    for (std::size_t i = 0; i < kNumRefFreqs; ++i) {
        excessDb[i] = (measLtas[i] - measAnchor) - (kRefLtasDb[i] - refAnchor);
        const double hfTaper = 1.0 / (1.0 + std::pow(kRefFreqs[i] / 6800.0, 4.0));
        targetCorrDb[i] = std::clamp(-0.92 * excessDb[i] * hfTaper, -12.0, 12.0);
    }

    // Estimate resonant peak (f0, Q) & spectral tilt
    double bestExcess = -1e9;
    double minResExcess = 1e9;
    double estF0 = 3400.0;
    double hiSum = 0.0, loSum = 0.0;
    int hiN = 0, loN = 0;
    for (std::size_t i = 0; i < kNumRefFreqs; ++i) {
        const double f = kRefFreqs[i];
        if (f >= 1200.0 && f <= 6500.0) {
            if (excessDb[i] > bestExcess) {
                bestExcess = excessDb[i];
                estF0 = f;
            }
            minResExcess = std::min(minResExcess, excessDb[i]);
        }
        if (f >= 2000.0 && f <= 6200.0) { hiSum += excessDb[i]; ++hiN; }
        if (f >= 110.0 && f <= 480.0) { loSum += excessDb[i]; ++loN; }
    }
    const double estQ = std::clamp(0.8 + 0.16 * std::max(bestExcess - minResExcess, 0.0), 0.7, 3.8);
    const double tilt = (hiSum / std::max(hiN, 1)) - (loSum / std::max(loN, 1));

    // 4. Fit 6-band minimum-phase neutralizer gains
    const auto fittedGains = fitBandsLevenbergMarquardt(targetCorrDb, sampleRate);

    // 5. Measure pre-EQ and post-EQ active RMS for precise level normalization
    double preSumSq = 0.0;
    for (double s : active) preSumSq += s * s;
    const double preRmsDbfs = 20.0 * std::log10(std::max(std::sqrt(preSumSq / static_cast<double>(active.size())), 1e-12));

    BiquadFilter hp;
    hp.snapCoeffs(BiquadCoeffs::makeHighPass(32.0, 0.707, sampleRate));
    std::array<BiquadFilter, 6> eq;
    for (std::size_t b = 0; b < 6; ++b) {
        if (b == 0) eq[b].snapCoeffs(BiquadCoeffs::makeLowShelf(kBandHz[b], fittedGains[b], sampleRate, 0.75));
        else if (b == 5) eq[b].snapCoeffs(BiquadCoeffs::makeHighShelf(kBandHz[b], fittedGains[b], sampleRate, 0.75));
        else eq[b].snapCoeffs(BiquadCoeffs::makePeaking(kBandHz[b], kBandQ[b], fittedGains[b], sampleRate));
    }

    double postSumSq = 0.0;
    for (double s : active) {
        double y = hp.processSample(s);
        for (auto& f : eq) y = f.processSample(y);
        postSumSq += y * y;
    }
    const double postRmsDbfs = 20.0 * std::log10(std::max(std::sqrt(postSumSq / static_cast<double>(active.size())), 1e-12));
    const double gainCompDb = std::clamp(kReferenceRmsDbfs - postRmsDbfs, -12.0, 12.0);

    result.rmsDbfs = static_cast<float>(preRmsDbfs);
    result.gainCompensationDb = static_cast<float>(gainCompDb);
    result.estimatedF0Hz = static_cast<float>(estF0);
    result.estimatedQ = static_cast<float>(estQ);
    result.spectralTiltDb = static_cast<float>(tilt);
    for (std::size_t i = 0; i < 6; ++i) {
        result.bandGainsDb[i] = static_cast<float>(fittedGains[i]);
    }
    result.isValid = true;
    return result;
}

bool CalibrationEngine::analyzeCapturedBuffer(const std::string& profileName,
                                              CalibrationProfileData& outProfile) {
    if (!captureComplete_.load(std::memory_order_acquire)) {
        return false;
    }
    const std::size_t n = std::min(captureWritePos_.load(std::memory_order_acquire), captureBuffer_.size());
    outProfile = analyzeBufferOffline(captureBuffer_.data(), n, sampleRate_, profileName);
    if (!outProfile.isValid) {
        return false;
    }
    setCustomProfile(outProfile);
    captureComplete_.store(false, std::memory_order_release);
    return true;
}

void CalibrationEngine::setCustomProfile(const CalibrationProfileData& profile) noexcept {
    const int nextSlot = 1 - activeCustomSlot_.load(std::memory_order_relaxed);
    customProfiles_[static_cast<std::size_t>(nextSlot)] = profile;
    activeCustomSlot_.store(nextSlot, std::memory_order_release);
    customVersion_.fetch_add(1, std::memory_order_release);
}

CalibrationProfileData CalibrationEngine::getCustomProfile() const noexcept {
    const int slot = activeCustomSlot_.load(std::memory_order_acquire);
    return customProfiles_[static_cast<std::size_t>(slot)];
}

void CalibrationEngine::setSourceParameters(SourceMode mode, float sourceMatch, bool snap) noexcept {
    const float clampedMatch = std::clamp(sourceMatch, 0.0f, 1.0f);
    const uint32_t ver = customVersion_.load(std::memory_order_acquire);
    if (mode != currentMode_ || std::abs(clampedMatch - currentSourceMatch_) > 1e-4f || ver != appliedCustomVersion_ || snap) {
        currentMode_ = mode;
        currentSourceMatch_ = clampedMatch;
        appliedCustomVersion_ = ver;
        filtersDirty_ = true;
        rebuildNeutralizerFilters(snap);
    }
}

void CalibrationEngine::rebuildNeutralizerFilters(bool snap) noexcept {
    // In v2.0, analytical presets (Default / Humbucker / Single / P90) are handled directly
    // via exact pole-zero RLC + aperture + position transfer inside PickupPhysicalDSP
    // (zero double-lowpassing, exact unity when Source == Target).
    // CalibrationEngine's 6-band minimum-phase neutralizer activates specifically for
    // the user's 10-second CustomCalibrated measurement!
    const bool useSixBand = (currentMode_ == SourceMode::CustomCalibrated) && (currentSourceMatch_ > 1e-5f);

    std::array<float, kNumBands> rawGains{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    float rawGainCompDb = 0.0f;

    if (useSixBand) {
        const auto& custom = customProfiles_[static_cast<std::size_t>(activeCustomSlot_.load(std::memory_order_acquire))];
        if (custom.isValid) {
            rawGains = custom.bandGainsDb;
            rawGainCompDb = custom.gainCompensationDb;
        }
    }

    const int ramp = snap ? 0 : coeffRampSamples_;
    const double match = useSixBand ? static_cast<double>(currentSourceMatch_) : 0.0;

    std::array<BiquadCoeffs, kNumBands> bandCoeffs;
    for (std::size_t b = 0; b < kNumBands; ++b) {
        const double gDb = std::clamp(static_cast<double>(rawGains[b]), -12.0, 12.0) * match;
        if (b == 0) {
            bandCoeffs[b] = BiquadCoeffs::makeLowShelf(kBandHz[b], gDb, sampleRate_, 0.75);
        } else if (b == kNumBands - 1) {
            bandCoeffs[b] = BiquadCoeffs::makeHighShelf(kBandHz[b], gDb, sampleRate_, 0.75);
        } else {
            bandCoeffs[b] = BiquadCoeffs::makePeaking(kBandHz[b], kBandQ[b], gDb, sampleRate_);
        }
    }

    for (auto& ch : chains_) {
        for (std::size_t b = 0; b < kNumBands; ++b) {
            if (snap) ch.bands[b].snapCoeffs(bandCoeffs[b]);
            else ch.bands[b].setTargetCoeffs(bandCoeffs[b], ramp);
        }
    }

    const float gainLin = useSixBand ? std::pow(10.0f, (rawGainCompDb * currentSourceMatch_) / 20.0f) : 1.0f;
    if (snap) gainCompLin_.snap(gainLin);
    else gainCompLin_.setTarget(gainLin);
    filtersDirty_ = false;
}

void CalibrationEngine::process(float* const* channels, int numChannels, int numSamples) noexcept {
    if (channels == nullptr || numChannels <= 0 || numSamples <= 0) {
        return;
    }

    const uint32_t ver = customVersion_.load(std::memory_order_acquire);
    if (ver != appliedCustomVersion_ || filtersDirty_) {
        appliedCustomVersion_ = ver;
        rebuildNeutralizerFilters(false);
    }

    if (currentMode_ != SourceMode::CustomCalibrated && !gainCompLin_.isSmoothing()) {
        return;
    }

    const int clampedCh = std::min(numChannels, kMaxChannels);
    for (int i = 0; i < numSamples; ++i) {
        const float gain = gainCompLin_.next();
        for (int ch = 0; ch < clampedCh; ++ch) {
            float* data = channels[ch];
            if (data == nullptr) continue;
            double y = chains_[static_cast<std::size_t>(ch)].hpf32.processSample(static_cast<double>(data[i]));
            for (auto& band : chains_[static_cast<std::size_t>(ch)].bands) {
                y = band.processSample(y);
            }
            data[i] = static_cast<float>(y) * gain;
        }
    }
}

double CalibrationEngine::getMagnitudeDb(double freqHz) const noexcept {
    if (currentMode_ != SourceMode::CustomCalibrated) {
        return 0.0;
    }
    const auto& c = chains_[0];
    double db = c.hpf32.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    for (const auto& b : c.bands) {
        db += b.targetCoeffs().magnitudeDb(freqHz, sampleRate_);
    }
    return db;
}

} // namespace openpickup

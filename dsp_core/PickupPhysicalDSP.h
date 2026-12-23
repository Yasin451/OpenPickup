#pragma once

#include <array>
#include <utility>

#include "dsp_core/Biquad.h"
#include "dsp_core/CalibrationEngine.h"
#include "dsp_core/OpenPickupModel.h"
#include "dsp_core/Smoother.h"

namespace openpickup {

struct CircuitParams {
    float potKOhm = -1.0f;       // <= 0 uses model defaultPotKOhm; otherwise 250 / 500 / 1000
    float cablePf = -1.0f;       // <= 0 uses model defaultCablePf; otherwise 100..1200 pF
    float virtualVolume = 1.0f;  // 0.0 .. 1.0
    float virtualTone = 1.0f;    // 0.0 .. 1.0
    float ampInputKOhm = 1000.0f;
};

/**
 * Pure C++20 zero-allocation physical guitar pickup & circuit DSP engine (v2.0).
 * Combines:
 *  - Exact bilinear pole-zero RLC substitution (zero double-lowpassing!)
 *  - Source-to-Target string-sampling position transfer (Neck <-> Mid <-> Bridge)
 *  - Magnetic coil aperture de-smearing (Humbucker <-> P90 <-> Single-Coil)
 *  - High-band causal pick-transient spank & Alnico upper-harmonic glass bloom
 *  - Virtual guitar electronics (Volume, Tone, Pot Ohms, Cable pF)
 */
class PickupPhysicalDSP {
public:
    static constexpr int kMaxChannels = 2;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    void setParameters(const PickupParams& pickup,
                       const CircuitParams& circuit,
                       bool snap = false) noexcept;

    void setParameters(const PickupParams& pickup,
                       const CircuitParams& circuit,
                       const SourceAcousticProfile& source,
                       bool snap = false) noexcept;

    [[nodiscard]] float processSample(int channel, float x) noexcept;
    void process(float* const* channels, int numChannels, int numSamples) noexcept;

    [[nodiscard]] static std::pair<double, double> computeRlcResonance(
        const PickupParams& pickup,
        const CircuitParams& circuit) noexcept;

    [[nodiscard]] double getMagnitudeDb(double freqHz) const noexcept;
    [[nodiscard]] double getSourceTransferMagnitudeDb(double freqHz) const noexcept;
    [[nodiscard]] int getLatencySamples() const noexcept { return 0; }

private:
    struct ChannelState {
        BiquadFilter hpf35;
        // Source-to-Target Position & Aperture transfer stages (unity when source == target or OffDirect)
        BiquadFilter posLowShelf;
        BiquadFilter posMidPeak;
        BiquadFilter apertureMudPeak;
        BiquadFilter apertureAirShelf;
        // Target pickup voicing & exact RLC / pole-zero transfer + ultrasonic hiss guard
        BiquadFilter lowShelf;
        BiquadFilter midPeak;
        BiquadFilter rlcStage;
        BiquadFilter ultrasonicGuard;
        BiquadFilter combNotch1;
        BiquadFilter combNotch2;
        BiquadFilter toneLowPass;
        // Phase-coherent high-band split for single-coil glass pick-transient spank
        BiquadFilter transientSplitHp;
        BiquadFilter magDcBlock;

        double envFast = 0.0;
        double envSlow = 0.0;

        void reset() noexcept {
            hpf35.reset();
            posLowShelf.reset();
            posMidPeak.reset();
            apertureMudPeak.reset();
            apertureAirShelf.reset();
            lowShelf.reset();
            midPeak.reset();
            rlcStage.reset();
            ultrasonicGuard.reset();
            combNotch1.reset();
            combNotch2.reset();
            toneLowPass.reset();
            transientSplitHp.reset();
            magDcBlock.reset();
            envFast = 0.0;
            envSlow = 0.0;
        }
    };

    double sampleRate_ = 48000.0;
    int coeffRampSamples_ = 240;
    bool highBandTransientMode_ = false; // true when pole-zero source transfer is active

    // Transient envelope coefficients (per-sample exact)
    double aFastAttack_ = 0.0;
    double aFastRelease_ = 0.0;
    double aSlowAttack_ = 0.0;
    double aSlowRelease_ = 0.0;

    LinearSmoother transientAmount_;
    LinearSmoother magSaturation_;
    LinearSmoother evenAsymmetry_;
    LinearSmoother outputGainLin_;

    std::array<ChannelState, kMaxChannels> ch_;
};

} // namespace openpickup

#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "dsp_core/Biquad.h"
#include "dsp_core/OpenPickupModel.h"
#include "dsp_core/Smoother.h"

namespace openpickup {

enum class SourceMode : int {
    DefaultTransparent = 0,     // Ready-to-play zero-setup balanced analytical baseline
    GenericHumbuckerBridge = 1, // Humbucker source (uses SourcePosition: Neck / Mid / Bridge)
    GenericHumbuckerNeck = 2,   // Explicit legacy Humbucker Neck source
    GenericSingleCoil = 3,      // Single-Coil source (uses SourcePosition: Neck / Mid / Bridge)
    GenericP90 = 4,             // P90 Soapbar source (uses SourcePosition: Neck / Mid / Bridge)
    CustomCalibrated = 5,       // Optional 10-second guided guitar calibration profile
    OffDirect = 6,              // Pure standalone target model (bypass source compensation)
    GenericSingleCoilBright = 7 // Explicit legacy Bright Bridge Single-Coil source
};

enum class SourcePosition : int {
    Neck = 0,
    Middle = 1,
    Bridge = 2
};

/**
 * Allocation-free physical source-pickup descriptor passed to PickupPhysicalDSP
 * for exact bilinear pole-zero RLC substitution, coil-aperture de-smearing,
 * and string-sampling position transfer (Neck <-> Middle <-> Bridge).
 */
struct SourceAcousticProfile {
    bool usePoleZeroRlc = false;     // true: replace source RLC pole with target RLC pole (zero double-lowpassing!)
    float rlcF0Hz = 3050.0f;         // Source pickup electrical resonant frequency f0 (Hz)
    float rlcQ = 1.50f;              // Source pickup electrical Q factor
    float positionNorm = 0.50f;      // 0.0 (Neck) .. 0.5 (Middle) .. 1.0 (Bridge)
    float apertureWidth = 0.45f;     // 0.05 (Single-Coil) .. 0.48 (P90) .. 1.0 (Humbucker)
    float inputLevelOffsetDb = 0.0f; // Typical source pickup output voltage offset (dB)
    float matchAmount = 1.0f;        // Scaled by user Source Match [0..1]
};

/**
 * Optional 10-second guided guitar calibration & zero-setup Default Source
 * Neutralizer engine.
 *
 * Real-time audio-thread guarantees:
 * - Zero heap allocations and zero locks in pushCaptureSamples() and process().
 * - Background analysis thread calls analyzeCapturedBuffer() and publishes the
 *   fitted 6-band minimum-phase neutralizer atomically via a wait-free slot.
 */
class CalibrationEngine {
public:
    static constexpr int kMaxChannels = 2;
    static constexpr int kNumBands = CalibrationProfileData::kNumBands;
    static constexpr double kCaptureDurationSec = 10.0;

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;

    // --- Default & Preset Source Profiles (Zero Calibration Needed) ---
    [[nodiscard]] static CalibrationProfileData getPresetProfile(SourceMode mode);
    [[nodiscard]] SourceAcousticProfile getActiveSourceProfile(SourceMode mode,
                                                               SourcePosition position,
                                                               float sourceMatch) const noexcept;

    // --- Optional 10-Second Guided Calibration Wizard Controls ---
    void startCalibrationCapture() noexcept;
    void cancelCalibrationCapture() noexcept;

    [[nodiscard]] bool isCapturing() const noexcept {
        return capturing_.load(std::memory_order_acquire);
    }
    [[nodiscard]] bool isCaptureReadyForAnalysis() const noexcept {
        return captureComplete_.load(std::memory_order_acquire);
    }
    [[nodiscard]] float getCaptureProgress() const noexcept;
    /**
     * Returns current guided calibration prompt step:
     *   0: Open strings (0 - 3 s)
     *   1: 12th-fret single notes (3 - 7 s)
     *   2: Full chords & strumming (7 - 10 s)
     */
    [[nodiscard]] int getCaptureStep() const noexcept;

    /**
     * Audio-thread capture tap (lock-free, allocation-free).
     */
    void pushCaptureSamples(const float* const* channels, int numChannels, int numSamples) noexcept;

    /**
     * Run off the audio thread (background worker): performs Welch FFT PSD,
     * 1/3-octave LTAS smoothing, level-invariant gating, and damped Gauss-Newton
     * 6-band minimum-phase neutralizer fitting. Publishes atomically on success.
     */
    bool analyzeCapturedBuffer(const std::string& profileName, CalibrationProfileData& outProfile);

    /**
     * Offline helper (used by unit tests and custom buffer analysis).
     */
    [[nodiscard]] static CalibrationProfileData analyzeBufferOffline(
        const float* monoSamples,
        std::size_t numSamples,
        double sampleRate,
        const std::string& profileName = "Calibrated Guitar");

    /**
     * Publish an externally loaded or calibrated profile wait-free to the audio thread.
     */
    void setCustomProfile(const CalibrationProfileData& profile) noexcept;
    [[nodiscard]] CalibrationProfileData getCustomProfile() const noexcept;

    // --- Real-Time Source Neutralizer Processing ---
    void setSourceParameters(SourceMode mode, float sourceMatch, bool snap = false) noexcept;

    void process(float* const* channels, int numChannels, int numSamples) noexcept;

    [[nodiscard]] double getMagnitudeDb(double freqHz) const noexcept;
    [[nodiscard]] int getLatencySamples() const noexcept { return 0; }

private:
    void rebuildNeutralizerFilters(bool snap) noexcept;

    struct ChannelChain {
        BiquadFilter hpf32;
        std::array<BiquadFilter, kNumBands> bands;

        void reset() noexcept {
            hpf32.reset();
            for (auto& b : bands) {
                b.reset();
            }
        }
    };

    double sampleRate_ = 48000.0;
    int coeffRampSamples_ = 240;

    // Pre-allocated capture buffer (allocated ONLY in prepare())
    std::vector<float> captureBuffer_;
    std::size_t captureTargetSamples_ = 480000;
    std::atomic<std::size_t> captureWritePos_{ 0 };
    std::atomic<bool> capturing_{ false };
    std::atomic<bool> captureComplete_{ false };

    // Wait-free double-buffered custom profile handoff
    std::array<CalibrationProfileData, 2> customProfiles_;
    std::atomic<int> activeCustomSlot_{ 0 };
    std::atomic<uint32_t> customVersion_{ 0 };
    uint32_t appliedCustomVersion_ = 0;

    SourceMode currentMode_ = SourceMode::DefaultTransparent;
    float currentSourceMatch_ = 1.0f;
    bool filtersDirty_ = true;

    LinearSmoother gainCompLin_;
    std::array<ChannelChain, kMaxChannels> chains_;
};

} // namespace openpickup

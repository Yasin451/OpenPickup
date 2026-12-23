#pragma once

#include <array>
#include <atomic>
#include <string>
#include <vector>

#include "dsp_core/BodyResonator.h"
#include "dsp_core/CalibrationEngine.h"
#include "dsp_core/NeuralResidual.h"
#include "dsp_core/OpenPickupModel.h"
#include "dsp_core/PickupPhysicalDSP.h"
#include "dsp_core/Smoother.h"

namespace openpickup {

struct EngineParameters {
    bool bypassed = false;
    bool muted = false;
    float inputTrimDb = 0.0f;
    float noiseGateDb = -78.0f;          // -96 dB = off

    SourceMode sourceMode = SourceMode::DefaultTransparent;
    SourcePosition sourcePosition = SourcePosition::Neck;
    float sourceMatch = 1.0f;            // 0.0 .. 1.0

    int slotAIndex = 0;
    int slotBIndex = 9;                  // e.g. Vintage Bucker
    float morphX = 0.0f;                 // 0.0 (Slot A) .. 1.0 (Slot B)
    float morphY = 0.0f;                 // -1.0 (Warm) .. +1.0 (Bright / Brightness adjust)

    // 2D Interactive Pickup Map multi-pickup morphing
    bool mapMorphEnabled = false;
    float mapX = 0.36f;                  // 0.0 .. 1.0
    float mapY = 0.89f;                  // 0.0 .. 1.0

    // Custom Lab fine voicing offsets (0 = exact factory model)
    float customLowDb = 0.0f;            // -6.0 .. +6.0 dB
    float customMidDb = 0.0f;            // -6.0 .. +6.0 dB
    float customResonanceShift = 0.0f;   // -1.0 .. +1.0 (inductance octave shift)

    float neuralMix = 1.0f;              // 0.0 (Pure DSP) .. 1.0 (Full Hybrid GRU-16)
    float bodyResonance = -1.0f;         // < 0 uses morphed model's default body mix; >=0 overrides [0..1]

    float virtualVolume = 1.0f;          // 0.0 .. 1.0
    float virtualTone = 1.0f;            // 0.0 .. 1.0
    float potKOhm = -1.0f;               // <= 0 auto (model default), or 250 / 500 / 1000
    float cablePf = -1.0f;               // <= 0 auto (model default), or 100..1000 pF

    float outputGainDb = 0.0f;
};

/**
 * Complete OpenPickup Real-Time Audio Engine (C++20, Zero JUCE Dependency).
 *
 * Full signal chain:
 *   1. Input Trim & Soft Noise Gate (+ Smart Idle Sleep detector)
 *   2. Optional Source Calibration Capture & Adaptive/Default Neutralizer
 *   3. Physical Pickup & 2D Morph DSP (RLC + Comb + Transient + Mag Saturation)
 *   4. Lightweight Causal RTNeural GRU-16 Residual (0-sample latency)
 *   5. Body Resonator (Solid / Semi-Hollow / Hollowbody / Dreadnought / Piezo)
 *   6. Virtual Guitar Circuit & Output Gain
 */
class OpenPickupEngine {
public:
    static constexpr int kMaxChannels = 2;
    static constexpr int kScopeSize = 1024;

    void prepare(double sampleRate, int maxBlockSize);
    void reset() noexcept;

    /**
     * Register built-in or user-imported .opm models off the audio thread.
     */
    void clearModels();
    int addModel(const OpenPickupModel& model);
    [[nodiscard]] int getNumModels() const noexcept { return static_cast<int>(models_.size()); }
    [[nodiscard]] const OpenPickupModel* getModel(int index) const noexcept;

    struct MapBlendContribution {
        int modelIndex = -1;
        float weight = 0.0f;
    };

    /**
     * Strictly allocation-free IDW multi-pickup blend calculation on the 2D Pickup Map.
     * Returns number of contributing pickups (1..4) sorted by descending weight.
     */
    [[nodiscard]] int computeMapBlendWeights(float mapX,
                                             float mapY,
                                             std::array<MapBlendContribution, 4>& outTop4) const noexcept;

    /**
     * Load custom neural weights for the currently dominant slot or map pickup (call off audio thread).
     */
    void syncNeuralWeightsForSelection(int slotAIndex, int slotBIndex, float morphX);
    void syncNeuralWeightsForMap(float mapX, float mapY);

    void updateParameters(const EngineParameters& params, bool snap = false) noexcept;

    /**
     * Strictly real-time safe audio processing (0 allocations, 0 locks, 0 latency).
     */
    void process(float* const* channels, int numChannels, int numSamples) noexcept;

    [[nodiscard]] int getLatencySamples() const noexcept { return 0; }
    [[nodiscard]] bool isIdleSleeping() const noexcept { return idleSleeping_.load(std::memory_order_relaxed); }

    [[nodiscard]] CalibrationEngine& calibration() noexcept { return calibration_; }
    [[nodiscard]] const CalibrationEngine& calibration() const noexcept { return calibration_; }

    // --- Thread-safe metering & live GUI transfer curve queries ---
    [[nodiscard]] float getInputPeakLinear() const noexcept { return inputPeak_.load(std::memory_order_relaxed); }
    [[nodiscard]] float getOutputPeakLinear() const noexcept { return outputPeak_.load(std::memory_order_relaxed); }

    void copyScopeBuffers(std::array<float, kScopeSize>& inOut,
                          std::array<float, kScopeSize>& outOut) const noexcept;

    [[nodiscard]] double getTotalMagnitudeDb(double freqHz) const noexcept;
    [[nodiscard]] double getSourceNeutralizerDb(double freqHz) const noexcept;
    [[nodiscard]] double getTargetPickupAndBodyDb(double freqHz) const noexcept;

private:
    double sampleRate_ = 48000.0;
    int maxBlockSize_ = 512;

    std::vector<OpenPickupModel> models_;
    int loadedNeuralModelIdx_ = -1;

    CalibrationEngine calibration_;
    PickupPhysicalDSP pickupDsp_;
    NeuralResidual neural_;
    BodyResonator body_;

    // Pre-allocated scratch buffers (allocated ONLY in prepare())
    std::array<std::vector<float>, kMaxChannels> dryCopy_;
    std::array<std::vector<float>, kMaxChannels> neutralCopy_;

    LinearSmoother inputTrimLin_;
    LinearSmoother outputGainLin_;
    LinearSmoother bypassWet_;
    LinearSmoother muteGain_;

    // Noise gate & idle sleep state
    float gateThresholdLin_ = 0.0f;
    float gateEnv_ = 0.0f;
    float gateGain_ = 1.0f;
    float gateAttackCoeff_ = 0.0f;
    float gateReleaseCoeff_ = 0.0f;

    int silentSampleCounter_ = 0;
    int idleThresholdSamples_ = 12000; // 250 ms
    std::atomic<bool> idleSleeping_{ false };

    // Lock-free meters & scope snapshots for GUI
    std::atomic<float> inputPeak_{ 0.0f };
    std::atomic<float> outputPeak_{ 0.0f };
    std::array<float, kScopeSize> scopeIn_{};
    std::array<float, kScopeSize> scopeOut_{};
    std::atomic<int> scopeWritePos_{ 0 };

    EngineParameters lastParams_;
    bool hasAppliedParams_ = false;
};

} // namespace openpickup

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace openpickup {

struct PickupParams {
    float inductanceH = 2.35f;
    float resistanceOhm = 5900.0f;
    float coilCapPf = 110.0f;
    float eddyDamping = 0.05f;
    float defaultPotKOhm = 250.0f;
    float defaultCablePf = 450.0f;

    float lowShelfHz = 180.0f;
    float lowShelfDb = 0.0f;
    float midVoicingHz = 680.0f;
    float midVoicingQ = 0.9f;
    float midVoicingDb = 0.0f;

    float combNotchHz = 3200.0f;
    float combNotchQ = 2.5f;
    float combNotchDb = 0.0f;
    float combHarmonicDb = 0.0f;

    float transientAmount = 0.0f;
    float magSaturation = 0.05f;
    float evenAsymmetry = 0.02f;
    float outputLevelDb = 0.0f;

    // Acoustic string-sampling position (0.0 = Neck, 0.25 = Pos 4, 0.50 = Middle, 0.75 = Pos 2, 1.0 = Bridge)
    float positionNorm = 0.5f;
    // Magnetic aperture width (0.05 = Narrow Single-Coil, 0.48 = P90, 1.00 = Wide Dual-Coil Humbucker)
    float apertureWidth = 0.05f;
};

struct BodyMode {
    float freqHz = 250.0f;
    float q = 3.0f;
    float gainDb = 0.0f;
};

enum class BodyType : int {
    Solid = 0,
    SemiHollow = 1,
    Hollowbody = 2,
    AcousticDreadnought = 3,
    PiezoSparkle = 4
};

struct BodyParams {
    static constexpr int kMaxModes = 4;

    BodyType type = BodyType::Solid;
    float defaultMix = 0.0f;
    float airResonanceHz = 120.0f;
    float airResonanceQ = 3.5f;
    float airResonanceDb = 0.0f;
    std::array<BodyMode, kMaxModes> modes{};
    int numModes = 0;
    float woodShelfHz = 4500.0f;
    float woodShelfDb = 0.0f;
};

struct CalibrationProfileData {
    static constexpr int kNumBands = 6;

    std::string name = "Default (Transparent)";
    float rmsDbfs = -22.0f;
    float gainCompensationDb = 0.0f;
    float estimatedF0Hz = 3400.0f;
    float estimatedQ = 1.4f;
    float spectralTiltDb = 0.0f;
    std::array<float, kNumBands> bandGainsDb{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    bool isValid = false;
};

struct OpenPickupModel {
    std::string schemaVersion = "1.0";
    std::string kind = "pickup_model"; // "pickup_model" or "calibration_profile"
    std::string id = "s_style_60s_vintage";
    std::string name = "S-Style '60s Vintage";
    std::string family = "Single-Coil";
    std::string author = "OpenPickup Project";
    std::string license = "CC0-1.0";
    std::string description;

    PickupParams pickup;
    BodyParams body;

    // Normalized [0..1] coordinates on the 2D Interactive Pickup Map
    float mapX = 0.5f;
    float mapY = 0.5f;
    bool showOnMap = true;

    bool hasNeuralResidual = false;
    int neuralSampleRate = 48000;
    int neuralHiddenSize = 16;
    std::string neuralJsonText; // Serialized RTNeural {"in_shape":..., "layers":...}

    bool hasCalibration = false;
    CalibrationProfileData calibration;

    static bool parseFromJsonString(std::string_view jsonText,
                                    OpenPickupModel& outModel,
                                    std::string& errorOut);

    static bool parseFromFile(const std::string& filePath,
                              OpenPickupModel& outModel,
                              std::string& errorOut);

    static std::string serializeToJsonString(const OpenPickupModel& model);

    static std::string serializeCalibrationProfile(const CalibrationProfileData& profile,
                                                   const std::string& id,
                                                   const std::string& author = "User");

    /**
     * Continuously morph electrical pickup & body parameters across 2D Morph Pad:
     *   morphX in [0, 1]  : blends Slot A -> Slot B
     *   morphY in [-1, 1] : shifts tonal contour from Warm Neck (-1) to Bright Bridge (+1)
     */
    [[nodiscard]] static OpenPickupModel morph(const OpenPickupModel& slotA,
                                               const OpenPickupModel& slotB,
                                               float morphX,
                                               float morphY = 0.0f);
};

} // namespace openpickup

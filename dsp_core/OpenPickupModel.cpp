#include "dsp_core/OpenPickupModel.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include <RTNeural/RTNeural.h> // Provides nlohmann::json cleanly

namespace openpickup {

namespace {

float readClampedFloat(const nlohmann::json& obj, const char* key, float defVal, float minVal, float maxVal) {
    if (!obj.contains(key) || !obj[key].is_number()) {
        return defVal;
    }
    const float v = obj[key].get<float>();
    if (!std::isfinite(v)) {
        return defVal;
    }
    return std::clamp(v, minVal, maxVal);
}

std::string readString(const nlohmann::json& obj, const char* key, const std::string& defVal = {}) {
    if (!obj.contains(key) || !obj[key].is_string()) {
        return defVal;
    }
    return obj[key].get<std::string>();
}

BodyType bodyTypeFromString(const std::string& s) noexcept {
    if (s == "semi_hollow") return BodyType::SemiHollow;
    if (s == "hollowbody") return BodyType::Hollowbody;
    if (s == "acoustic_dreadnought") return BodyType::AcousticDreadnought;
    if (s == "piezo_sparkle") return BodyType::PiezoSparkle;
    return BodyType::Solid;
}

const char* bodyTypeToString(BodyType t) noexcept {
    switch (t) {
        case BodyType::SemiHollow: return "semi_hollow";
        case BodyType::Hollowbody: return "hollowbody";
        case BodyType::AcousticDreadnought: return "acoustic_dreadnought";
        case BodyType::PiezoSparkle: return "piezo_sparkle";
        case BodyType::Solid:
        default: return "solid";
    }
}

float lerp(float a, float b, float t) noexcept {
    return a + (b - a) * t;
}

} // namespace

bool OpenPickupModel::parseFromJsonString(std::string_view jsonText,
                                          OpenPickupModel& outModel,
                                          std::string& errorOut) {
    errorOut.clear();
    nlohmann::json root;
    try {
        root = nlohmann::json::parse(jsonText.begin(), jsonText.end());
    } catch (const std::exception& e) {
        errorOut = std::string("JSON parse error: ") + e.what();
        return false;
    }

    if (!root.is_object()) {
        errorOut = "Root JSON value must be an object.";
        return false;
    }

    const std::string version = readString(root, "schema_version");
    if (version != "1.0") {
        errorOut = "Unsupported or missing schema_version (expected \"1.0\").";
        return false;
    }

    OpenPickupModel model;
    model.schemaVersion = version;
    model.kind = readString(root, "kind", "pickup_model");
    model.id = readString(root, "id");
    model.name = readString(root, "name");
    model.family = readString(root, "family", "Custom");
    model.author = readString(root, "author", "Unknown");
    model.license = readString(root, "license", "CC0-1.0");
    model.description = readString(root, "description");

    if (model.id.empty() || model.name.empty()) {
        errorOut = "Missing required metadata fields: 'id' and 'name'.";
        return false;
    }

    if (model.kind != "pickup_model" && model.kind != "calibration_profile") {
        errorOut = "Invalid 'kind' field (expected 'pickup_model' or 'calibration_profile').";
        return false;
    }

    if (model.kind == "pickup_model") {
        if (!root.contains("pickup") || !root["pickup"].is_object()) {
            errorOut = "Missing 'pickup' parameter object.";
            return false;
        }
        const auto& p = root["pickup"];
        model.pickup.inductanceH = readClampedFloat(p, "inductance_h", 2.35f, 0.1f, 20.0f);
        model.pickup.resistanceOhm = readClampedFloat(p, "resistance_ohm", 5900.0f, 100.0f, 50000.0f);
        model.pickup.coilCapPf = readClampedFloat(p, "coil_cap_pf", 110.0f, 10.0f, 1000.0f);
        model.pickup.eddyDamping = readClampedFloat(p, "eddy_damping", 0.05f, 0.0f, 2.0f);
        model.pickup.defaultPotKOhm = readClampedFloat(p, "default_pot_kohm", 250.0f, 50.0f, 2000.0f);
        model.pickup.defaultCablePf = readClampedFloat(p, "default_cable_pf", 450.0f, 50.0f, 2500.0f);

        model.pickup.lowShelfHz = readClampedFloat(p, "low_shelf_hz", 180.0f, 40.0f, 600.0f);
        model.pickup.lowShelfDb = readClampedFloat(p, "low_shelf_db", 0.0f, -12.0f, 12.0f);
        model.pickup.midVoicingHz = readClampedFloat(p, "mid_voicing_hz", 680.0f, 150.0f, 4000.0f);
        model.pickup.midVoicingQ = readClampedFloat(p, "mid_voicing_q", 0.9f, 0.2f, 10.0f);
        model.pickup.midVoicingDb = readClampedFloat(p, "mid_voicing_db", 0.0f, -12.0f, 12.0f);

        model.pickup.combNotchHz = readClampedFloat(p, "comb_notch_hz", 3200.0f, 200.0f, 12000.0f);
        model.pickup.combNotchQ = readClampedFloat(p, "comb_notch_q", 2.5f, 0.3f, 12.0f);
        model.pickup.combNotchDb = readClampedFloat(p, "comb_notch_db", 0.0f, -18.0f, 12.0f);
        model.pickup.combHarmonicDb = readClampedFloat(p, "comb_harmonic_db", 0.0f, -18.0f, 12.0f);

        model.pickup.transientAmount = readClampedFloat(p, "transient_amount", 0.0f, -1.0f, 1.0f);
        model.pickup.magSaturation = readClampedFloat(p, "mag_saturation", 0.05f, 0.0f, 1.0f);
        model.pickup.evenAsymmetry = readClampedFloat(p, "even_asymmetry", 0.02f, -0.25f, 0.25f);
        model.pickup.outputLevelDb = readClampedFloat(p, "output_level_db", 0.0f, -18.0f, 18.0f);

        // Acoustic position & magnetic aperture (optional in schema v1.0; inferred smartly if omitted)
        float defaultPos = 0.5f;
        if (model.id.find("neck_mid") != std::string::npos) defaultPos = 0.25f;
        else if (model.id.find("bridge_mid") != std::string::npos) defaultPos = 0.75f;
        else if (model.id.find("neck") != std::string::npos || model.id.find("jazz") != std::string::npos ||
                 model.id.find("vintage_60s") != std::string::npos) defaultPos = 0.0f;
        else if (model.id.find("bridge") != std::string::npos || model.id.find("modern_high") != std::string::npos ||
                 model.id.find("classic_rock") != std::string::npos || model.id.find("piezo") != std::string::npos) defaultPos = 1.0f;

        if (p.contains("position_norm") && p["position_norm"].is_number()) {
            model.pickup.positionNorm = readClampedFloat(p, "position_norm", defaultPos, 0.0f, 1.0f);
        } else if (p.contains("position") && p["position"].is_string()) {
            const std::string posStr = p["position"].get<std::string>();
            if (posStr == "neck") model.pickup.positionNorm = 0.0f;
            else if (posStr == "neck_mid") model.pickup.positionNorm = 0.25f;
            else if (posStr == "middle") model.pickup.positionNorm = 0.5f;
            else if (posStr == "bridge_mid") model.pickup.positionNorm = 0.75f;
            else if (posStr == "bridge") model.pickup.positionNorm = 1.0f;
            else model.pickup.positionNorm = defaultPos;
        } else {
            model.pickup.positionNorm = defaultPos;
        }

        float defaultAperture = 0.05f;
        if (model.family == "Humbucker" || model.id.find("hb_") == 0) {
            defaultAperture = (model.id.find("split") != std::string::npos) ? 0.35f : 1.0f;
        } else if (model.family == "P90" || model.id.find("p90") != std::string::npos) {
            defaultAperture = 0.48f;
        } else if (model.family == "Acoustic") {
            defaultAperture = 0.0f;
        }
        model.pickup.apertureWidth = readClampedFloat(p, "aperture_width", defaultAperture, 0.0f, 1.0f);

        if (root.contains("body") && root["body"].is_object()) {
            const auto& b = root["body"];
            model.body.type = bodyTypeFromString(readString(b, "type", "solid"));
            model.body.defaultMix = readClampedFloat(b, "default_mix", 0.0f, 0.0f, 1.0f);
            model.body.airResonanceHz = readClampedFloat(b, "air_resonance_hz", 120.0f, 60.0f, 400.0f);
            model.body.airResonanceQ = readClampedFloat(b, "air_resonance_q", 3.5f, 0.5f, 12.0f);
            model.body.airResonanceDb = readClampedFloat(b, "air_resonance_db", 0.0f, -12.0f, 12.0f);
            model.body.woodShelfHz = readClampedFloat(b, "wood_shelf_hz", 4500.0f, 1000.0f, 12000.0f);
            model.body.woodShelfDb = readClampedFloat(b, "wood_shelf_db", 0.0f, -12.0f, 12.0f);

            model.body.numModes = 0;
            if (b.contains("modes") && b["modes"].is_array()) {
                for (const auto& m : b["modes"]) {
                    if (model.body.numModes >= BodyParams::kMaxModes) {
                        break;
                    }
                    if (m.is_object()) {
                        BodyMode bm;
                        bm.freqHz = readClampedFloat(m, "freq_hz", 300.0f, 60.0f, 12000.0f);
                        bm.q = readClampedFloat(m, "q", 3.0f, 0.4f, 12.0f);
                        bm.gainDb = readClampedFloat(m, "gain_db", 0.0f, -12.0f, 12.0f);
                        model.body.modes[static_cast<std::size_t>(model.body.numModes++)] = bm;
                    }
                }
            }
        }

        if (root.contains("map_position") && root["map_position"].is_object()) {
            const auto& mp = root["map_position"];
            model.mapX = readClampedFloat(mp, "x", 0.5f, 0.0f, 1.0f);
            model.mapY = readClampedFloat(mp, "y", 0.5f, 0.0f, 1.0f);
            model.showOnMap = mp.value("enabled", true);
        }

        if (root.contains("neural_residual") && root["neural_residual"].is_object()) {
            const auto& nr = root["neural_residual"];
            const bool enabled = nr.value("enabled", false);
            if (enabled && nr.contains("rtneural") && nr["rtneural"].is_object()) {
                const auto& rt = nr["rtneural"];
                if (rt.contains("layers") && rt["layers"].is_array() && rt["layers"].size() == 2) {
                    model.hasNeuralResidual = true;
                    model.neuralSampleRate = nr.value("sample_rate", 48000);
                    model.neuralHiddenSize = nr.value("hidden_size", 16);
                    model.neuralJsonText = rt.dump();
                } else {
                    errorOut = "Invalid neural_residual.rtneural layer definition.";
                    return false;
                }
            }
        }
    }

    if (root.contains("calibration") && root["calibration"].is_object()) {
        const auto& c = root["calibration"];
        model.hasCalibration = true;
        model.calibration.isValid = true;
        model.calibration.name = readString(c, "name", model.name);
        model.calibration.rmsDbfs = readClampedFloat(c, "rms_dbfs", -22.0f, -60.0f, 0.0f);
        model.calibration.gainCompensationDb = readClampedFloat(c, "gain_compensation_db", 0.0f, -12.0f, 12.0f);
        model.calibration.estimatedF0Hz = readClampedFloat(c, "estimated_f0_hz", 3400.0f, 800.0f, 9000.0f);
        model.calibration.estimatedQ = readClampedFloat(c, "estimated_q", 1.4f, 0.4f, 6.0f);
        model.calibration.spectralTiltDb = readClampedFloat(c, "spectral_tilt_db", 0.0f, -24.0f, 24.0f);

        if (c.contains("band_gains_db") && c["band_gains_db"].is_array() &&
            c["band_gains_db"].size() == CalibrationProfileData::kNumBands) {
            for (std::size_t i = 0; i < CalibrationProfileData::kNumBands; ++i) {
                const float g = c["band_gains_db"][i].is_number() ? c["band_gains_db"][i].get<float>() : 0.0f;
                model.calibration.bandGainsDb[i] = std::clamp(g, -12.0f, 12.0f);
            }
        }
    } else if (model.kind == "calibration_profile") {
        errorOut = "Calibration profile .opm must contain a 'calibration' object.";
        return false;
    }

    outModel = std::move(model);
    return true;
}

bool OpenPickupModel::parseFromFile(const std::string& filePath,
                                    OpenPickupModel& outModel,
                                    std::string& errorOut) {
    std::ifstream ifs(filePath, std::ios::binary);
    if (!ifs.is_open()) {
        errorOut = "Could not open file: " + filePath;
        return false;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return parseFromJsonString(oss.str(), outModel, errorOut);
}

std::string OpenPickupModel::serializeToJsonString(const OpenPickupModel& model) {
    nlohmann::json root;
    root["schema_version"] = model.schemaVersion;
    root["kind"] = model.kind;
    root["id"] = model.id;
    root["name"] = model.name;
    root["family"] = model.family;
    root["author"] = model.author;
    root["license"] = model.license;
    root["description"] = model.description;

    if (model.kind == "pickup_model") {
        root["pickup"] = {
            { "inductance_h", model.pickup.inductanceH },
            { "resistance_ohm", model.pickup.resistanceOhm },
            { "coil_cap_pf", model.pickup.coilCapPf },
            { "eddy_damping", model.pickup.eddyDamping },
            { "default_pot_kohm", model.pickup.defaultPotKOhm },
            { "default_cable_pf", model.pickup.defaultCablePf },
            { "low_shelf_hz", model.pickup.lowShelfHz },
            { "low_shelf_db", model.pickup.lowShelfDb },
            { "mid_voicing_hz", model.pickup.midVoicingHz },
            { "mid_voicing_q", model.pickup.midVoicingQ },
            { "mid_voicing_db", model.pickup.midVoicingDb },
            { "comb_notch_hz", model.pickup.combNotchHz },
            { "comb_notch_q", model.pickup.combNotchQ },
            { "comb_notch_db", model.pickup.combNotchDb },
            { "comb_harmonic_db", model.pickup.combHarmonicDb },
            { "transient_amount", model.pickup.transientAmount },
            { "mag_saturation", model.pickup.magSaturation },
            { "even_asymmetry", model.pickup.evenAsymmetry },
            { "output_level_db", model.pickup.outputLevelDb },
            { "position_norm", model.pickup.positionNorm },
            { "aperture_width", model.pickup.apertureWidth }
        };

        nlohmann::json modesJson = nlohmann::json::array();
        for (int i = 0; i < model.body.numModes && i < BodyParams::kMaxModes; ++i) {
            const auto& m = model.body.modes[static_cast<std::size_t>(i)];
            modesJson.push_back({ { "freq_hz", m.freqHz }, { "q", m.q }, { "gain_db", m.gainDb } });
        }
        root["body"] = {
            { "type", bodyTypeToString(model.body.type) },
            { "default_mix", model.body.defaultMix },
            { "air_resonance_hz", model.body.airResonanceHz },
            { "air_resonance_q", model.body.airResonanceQ },
            { "air_resonance_db", model.body.airResonanceDb },
            { "modes", modesJson },
            { "wood_shelf_hz", model.body.woodShelfHz },
            { "wood_shelf_db", model.body.woodShelfDb }
        };

        root["map_position"] = {
            { "x", model.mapX },
            { "y", model.mapY },
            { "enabled", model.showOnMap }
        };

        if (model.hasNeuralResidual && !model.neuralJsonText.empty()) {
            root["neural_residual"] = {
                { "enabled", true },
                { "sample_rate", model.neuralSampleRate },
                { "hidden_size", model.neuralHiddenSize },
                { "rtneural", nlohmann::json::parse(model.neuralJsonText) }
            };
        } else {
            root["neural_residual"] = {
                { "enabled", false },
                { "sample_rate", 48000 },
                { "rtneural", nullptr }
            };
        }
    }

    if (model.hasCalibration) {
        root["calibration"] = {
            { "name", model.calibration.name },
            { "rms_dbfs", model.calibration.rmsDbfs },
            { "gain_compensation_db", model.calibration.gainCompensationDb },
            { "estimated_f0_hz", model.calibration.estimatedF0Hz },
            { "estimated_q", model.calibration.estimatedQ },
            { "spectral_tilt_db", model.calibration.spectralTiltDb },
            { "band_gains_db", model.calibration.bandGainsDb }
        };
    }

    return root.dump(2);
}

std::string OpenPickupModel::serializeCalibrationProfile(const CalibrationProfileData& profile,
                                                         const std::string& id,
                                                         const std::string& author) {
    OpenPickupModel wrapper;
    wrapper.kind = "calibration_profile";
    wrapper.id = id.empty() ? "custom_guitar_profile" : id;
    wrapper.name = profile.name.empty() ? "Custom Calibrated Guitar" : profile.name;
    wrapper.family = "Source Calibration";
    wrapper.author = author;
    wrapper.license = "CC0-1.0";
    wrapper.description = "User-calibrated OpenPickup source guitar neutralizer profile.";
    wrapper.hasCalibration = true;
    wrapper.calibration = profile;
    return serializeToJsonString(wrapper);
}

OpenPickupModel OpenPickupModel::morph(const OpenPickupModel& a,
                                       const OpenPickupModel& b,
                                       float morphX,
                                       float morphY) {
    const float t = std::clamp(morphX, 0.0f, 1.0f);
    const float y = std::clamp(morphY, -1.0f, 1.0f);

    OpenPickupModel out = (t < 0.5f) ? a : b;
    out.pickup.inductanceH = lerp(a.pickup.inductanceH, b.pickup.inductanceH, t);
    out.pickup.resistanceOhm = lerp(a.pickup.resistanceOhm, b.pickup.resistanceOhm, t);
    out.pickup.coilCapPf = lerp(a.pickup.coilCapPf, b.pickup.coilCapPf, t);
    out.pickup.eddyDamping = lerp(a.pickup.eddyDamping, b.pickup.eddyDamping, t);
    out.pickup.defaultPotKOhm = lerp(a.pickup.defaultPotKOhm, b.pickup.defaultPotKOhm, t);
    out.pickup.defaultCablePf = lerp(a.pickup.defaultCablePf, b.pickup.defaultCablePf, t);

    out.pickup.lowShelfHz = lerp(a.pickup.lowShelfHz, b.pickup.lowShelfHz, t);
    out.pickup.lowShelfDb = lerp(a.pickup.lowShelfDb, b.pickup.lowShelfDb, t);
    out.pickup.midVoicingHz = lerp(a.pickup.midVoicingHz, b.pickup.midVoicingHz, t);
    out.pickup.midVoicingQ = lerp(a.pickup.midVoicingQ, b.pickup.midVoicingQ, t);
    out.pickup.midVoicingDb = lerp(a.pickup.midVoicingDb, b.pickup.midVoicingDb, t);

    out.pickup.combNotchHz = lerp(a.pickup.combNotchHz, b.pickup.combNotchHz, t);
    out.pickup.combNotchQ = lerp(a.pickup.combNotchQ, b.pickup.combNotchQ, t);
    out.pickup.combNotchDb = lerp(a.pickup.combNotchDb, b.pickup.combNotchDb, t);
    out.pickup.combHarmonicDb = lerp(a.pickup.combHarmonicDb, b.pickup.combHarmonicDb, t);

    out.pickup.transientAmount = lerp(a.pickup.transientAmount, b.pickup.transientAmount, t);
    out.pickup.magSaturation = lerp(a.pickup.magSaturation, b.pickup.magSaturation, t);
    out.pickup.evenAsymmetry = lerp(a.pickup.evenAsymmetry, b.pickup.evenAsymmetry, t);
    out.pickup.outputLevelDb = lerp(a.pickup.outputLevelDb, b.pickup.outputLevelDb, t);
    out.pickup.positionNorm = lerp(a.pickup.positionNorm, b.pickup.positionNorm, t);
    out.pickup.apertureWidth = lerp(a.pickup.apertureWidth, b.pickup.apertureWidth, t);

    // Apply Y-axis 2D Morph Pad contour: -1 (Warm Neck) .. +1 (Bright Bridge)
    if (std::abs(y) > 1e-4f) {
        // Shift inductance subtly (lower inductance = brighter bridge resonance)
        out.pickup.inductanceH = std::clamp(out.pickup.inductanceH * std::pow(2.0f, -0.22f * y), 0.35f, 12.0f);
        out.pickup.lowShelfDb = std::clamp(out.pickup.lowShelfDb - 2.2f * y, -12.0f, 12.0f);
        out.pickup.transientAmount = std::clamp(out.pickup.transientAmount + 0.18f * y, -1.0f, 1.0f);
    }

    // Morph body resonator smoothly
    out.body.defaultMix = lerp(a.body.defaultMix, b.body.defaultMix, t);
    out.body.airResonanceHz = lerp(a.body.airResonanceHz, b.body.airResonanceHz, t);
    out.body.airResonanceQ = lerp(a.body.airResonanceQ, b.body.airResonanceQ, t);
    out.body.airResonanceDb = lerp(a.body.airResonanceDb, b.body.airResonanceDb, t);
    out.body.woodShelfHz = lerp(a.body.woodShelfHz, b.body.woodShelfHz, t);
    out.body.woodShelfDb = lerp(a.body.woodShelfDb, b.body.woodShelfDb, t);

    const int maxModes = std::max(a.body.numModes, b.body.numModes);
    out.body.numModes = maxModes;
    for (int i = 0; i < maxModes && i < BodyParams::kMaxModes; ++i) {
        const auto idx = static_cast<std::size_t>(i);
        const bool hasA = i < a.body.numModes;
        const bool hasB = i < b.body.numModes;
        const BodyMode ma = hasA ? a.body.modes[idx] : BodyMode{ hasB ? b.body.modes[idx].freqHz : 300.0f, 3.0f, 0.0f };
        const BodyMode mb = hasB ? b.body.modes[idx] : BodyMode{ hasA ? a.body.modes[idx].freqHz : 300.0f, 3.0f, 0.0f };
        out.body.modes[idx].freqHz = lerp(ma.freqHz, mb.freqHz, t);
        out.body.modes[idx].q = lerp(ma.q, mb.q, t);
        out.body.modes[idx].gainDb = lerp(ma.gainDb, mb.gainDb, t);
    }

    return out;
}

} // namespace openpickup

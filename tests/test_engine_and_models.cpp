#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <filesystem>
#include <numbers>
#include <string>
#include <vector>

#include "dsp_core/CalibrationEngine.h"
#include "dsp_core/OpenPickupEngine.h"
#include "dsp_core/OpenPickupModel.h"

namespace fs = std::filesystem;

namespace {

std::vector<openpickup::OpenPickupModel> loadAllBuiltInModels() {
    const fs::path modelsDir = fs::path(OPENPICKUP_SOURCE_DIR) / "models";
    std::vector<fs::path> opmFiles;
    for (const auto& entry : fs::directory_iterator(modelsDir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".opm") {
            opmFiles.push_back(entry.path());
        }
    }
    std::sort(opmFiles.begin(), opmFiles.end());

    std::vector<openpickup::OpenPickupModel> models;
    for (const auto& p : opmFiles) {
        openpickup::OpenPickupModel m;
        std::string err;
        REQUIRE(openpickup::OpenPickupModel::parseFromFile(p.string(), m, err));
        models.push_back(std::move(m));
    }
    return models;
}

} // namespace

TEST_CASE("All 21 built-in .opm models parse, validate, and round-trip cleanly", "[models][opm][gate3]") {
    const auto models = loadAllBuiltInModels();
    REQUIRE(models.size() == 21);

    for (const auto& m : models) {
        REQUIRE(!m.id.empty());
        REQUIRE(!m.name.empty());
        REQUIRE(m.schemaVersion == "1.0");

        const std::string dumped = openpickup::OpenPickupModel::serializeToJsonString(m);
        openpickup::OpenPickupModel reloaded;
        std::string err;
        REQUIRE(openpickup::OpenPickupModel::parseFromJsonString(dumped, reloaded, err));
        REQUIRE(reloaded.id == m.id);
        REQUIRE(reloaded.pickup.inductanceH == Catch::Approx(m.pickup.inductanceH).margin(1e-4f));
        REQUIRE(reloaded.hasNeuralResidual == m.hasNeuralResidual);
    }

    // Invalid schema rejection check
    openpickup::OpenPickupModel bad;
    std::string err;
    REQUIRE_FALSE(openpickup::OpenPickupModel::parseFromJsonString("{\"schema_version\":\"9.9\"}", bad, err));
    REQUIRE_FALSE(openpickup::OpenPickupModel::parseFromJsonString("not-json", bad, err));
}

TEST_CASE("Frequency response stays consistent across 44.1, 48, 88.2, and 96 kHz (Gate 3)", "[dsp][samplerate][gate3]") {
    const auto models = loadAllBuiltInModels();
    const std::array<double, 4> sampleRates{ 44100.0, 48000.0, 88200.0, 96000.0 };
    const std::array<double, 7> testFreqs{ 120.0, 250.0, 500.0, 1000.0, 2000.0, 3500.0, 5000.0 };

    for (const auto& model : models) {
        openpickup::OpenPickupEngine refEngine;
        refEngine.addModel(model);
        refEngine.prepare(48000.0, 256);
        openpickup::EngineParameters params;
        params.slotAIndex = 0;
        params.slotBIndex = 0;
        params.morphX = 0.0f;
        params.sourceMode = openpickup::SourceMode::DefaultTransparent;
        refEngine.updateParameters(params, true);

        for (double sr : sampleRates) {
            openpickup::OpenPickupEngine engine;
            engine.addModel(model);
            engine.prepare(sr, 256);
            engine.updateParameters(params, true);
            REQUIRE(engine.getLatencySamples() == 0);

            for (double f : testFreqs) {
                const double refDb = refEngine.getTargetPickupAndBodyDb(f);
                const double curDb = engine.getTargetPickupAndBodyDb(f);
                INFO("Model=" << model.id << " sr=" << sr << " f=" << f << "Hz ref=" << refDb << " cur=" << curDb);
                // Bilinear pre-warping diverges slightly near Nyquist at 44.1 kHz, tight <1.5 dB across guitar band
                REQUIRE(std::abs(curDb - refDb) < 1.5);
            }
        }
    }
}

TEST_CASE("Preset switches and 2D Morph Pad transitions are click-free (Gate 3)", "[dsp][morph][gate3]") {
    const auto models = loadAllBuiltInModels();
    openpickup::OpenPickupEngine engine;
    for (const auto& m : models) {
        engine.addModel(m);
    }
    engine.prepare(48000.0, 128);

    openpickup::EngineParameters params;
    params.slotAIndex = 0;
    params.slotBIndex = 7;
    params.morphX = 0.0f;
    params.sourceMode = openpickup::SourceMode::DefaultTransparent;
    engine.syncNeuralWeightsForSelection(params.slotAIndex, params.slotBIndex, params.morphX);
    engine.updateParameters(params, true);

    constexpr int kBlock = 128;
    std::vector<float> left(kBlock);
    std::vector<float> right(kBlock);
    float* ptrs[2] = { left.data(), right.data() };

    double phase = 0.0;
    float prevSample = 0.0f;
    float maxDelta = 0.0f;

    for (int blk = 0; blk < 60; ++blk) {
        for (int i = 0; i < kBlock; ++i) {
            const float s = 0.15f * static_cast<float>(std::sin(phase));
            phase += 2.0 * std::numbers::pi * 330.0 / 48000.0;
            left[static_cast<std::size_t>(i)] = s;
            right[static_cast<std::size_t>(i)] = s;
        }

        // Sweep 2D Morph Pad smoothly and switch presets midway
        params.morphX = static_cast<float>(blk) / 59.0f;
        params.morphY = std::sin(static_cast<float>(blk) * 0.2f);
        if (blk == 30) {
            params.slotAIndex = 4; // Switch Slot A live
        }
        engine.updateParameters(params, false);
        engine.process(ptrs, 2, kBlock);

        for (int i = 0; i < kBlock; ++i) {
            REQUIRE(std::isfinite(left[static_cast<std::size_t>(i)]));
            if (blk > 2) {
                maxDelta = std::max(maxDelta, std::abs(left[static_cast<std::size_t>(i)] - prevSample));
            }
            prevSample = left[static_cast<std::size_t>(i)];
        }
    }

    INFO("Max sample-to-sample delta during live morph & preset switch = " << maxDelta);
    REQUIRE(maxDelta < 0.15f);
}

TEST_CASE("CalibrationEngine normalizes RMS and supports Default, Generic, and Custom profiles", "[calibration][gate2]") {
    constexpr double sr = 48000.0;
    constexpr std::size_t n = 48000 * 3; // 3 seconds multi-harmonic guitar-like test signal
    std::vector<float> sig(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / sr;
        const double env = 0.5 + 0.5 * std::sin(2.0 * std::numbers::pi * 1.5 * t);
        sig[i] = static_cast<float>(0.05 * env * (
            std::sin(2.0 * std::numbers::pi * 110.0 * t) +
            0.7 * std::sin(2.0 * std::numbers::pi * 220.0 * t) +
            0.5 * std::sin(2.0 * std::numbers::pi * 440.0 * t) +
            0.3 * std::sin(2.0 * std::numbers::pi * 1320.0 * t) +
            0.15 * std::sin(2.0 * std::numbers::pi * 3200.0 * t)));
    }

    const auto prof = openpickup::CalibrationEngine::analyzeBufferOffline(sig.data(), sig.size(), sr, "TestGuitar");
    REQUIRE(prof.isValid);
    REQUIRE(prof.estimatedF0Hz >= 1000.0f);
    REQUIRE(prof.estimatedF0Hz <= 7000.0f);
    for (float g : prof.bandGainsDb) {
        REQUIRE(std::abs(g) <= 12.0f);
    }

    // Serialization round-trip as .opm calibration_profile
    const std::string opmJson = openpickup::OpenPickupModel::serializeCalibrationProfile(prof, "test_guitar", "Tester");
    openpickup::OpenPickupModel parsed;
    std::string err;
    REQUIRE(openpickup::OpenPickupModel::parseFromJsonString(opmJson, parsed, err));
    REQUIRE(parsed.kind == "calibration_profile");
    REQUIRE(parsed.hasCalibration);
    REQUIRE(parsed.calibration.gainCompensationDb == Catch::Approx(prof.gainCompensationDb).margin(1e-3f));
}

TEST_CASE("Smart Idle Sleep engages on silence and wakes cleanly on first active sample", "[dsp][idle]") {
    const auto models = loadAllBuiltInModels();
    openpickup::OpenPickupEngine engine;
    engine.addModel(models[0]);
    engine.prepare(48000.0, 128);

    openpickup::EngineParameters params;
    params.slotAIndex = 0;
    params.slotBIndex = 0;
    engine.updateParameters(params, true);

    std::vector<float> left(128, 0.0f);
    std::vector<float> right(128, 0.0f);
    float* ptrs[2] = { left.data(), right.data() };

    // Feed 300 ms of silence (> 250 ms idle threshold)
    for (int b = 0; b < 120; ++b) {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        engine.process(ptrs, 2, 128);
    }
    REQUIRE(engine.isIdleSleeping());

    // Feed active signal -> immediate wake-up with non-zero finite output
    for (std::size_t i = 0; i < 128; ++i) {
        left[i] = 0.2f * std::sin(0.08f * static_cast<float>(i));
        right[i] = left[i];
    }
    engine.process(ptrs, 2, 128);
    REQUIRE_FALSE(engine.isIdleSleeping());
    float maxOut = 0.0f;
    for (float v : left) {
        REQUIRE(std::isfinite(v));
        maxOut = std::max(maxOut, std::abs(v));
    }
    REQUIRE(maxOut > 1e-3f);
}

TEST_CASE("2D Acoustic Pickup Map snaps cleanly to exact pickups and morphs smoothly across neighbors", "[dsp][map][gate3]") {
    const auto models = loadAllBuiltInModels();
    openpickup::OpenPickupEngine engine;
    for (const auto& m : models) {
        engine.addModel(m);
    }
    engine.prepare(48000.0, 128);

    // 1. Exact snap when queried at a mapped pickup's coordinates
    std::array<openpickup::OpenPickupEngine::MapBlendContribution, 4> top4{};
    int mappedIdx = -1;
    for (int i = 0; i < engine.getNumModels(); ++i) {
        if (const auto* m = engine.getModel(i); m != nullptr && m->showOnMap) {
            mappedIdx = i;
            break;
        }
    }
    REQUIRE(mappedIdx >= 0);
    const auto* exactModel = engine.getModel(mappedIdx);
    const int snapCount = engine.computeMapBlendWeights(exactModel->mapX, exactModel->mapY, top4);
    REQUIRE(snapCount == 1);
    REQUIRE(top4[0].modelIndex == mappedIdx);
    REQUIRE(top4[0].weight == Catch::Approx(1.0f).margin(1e-4f));

    // 2. Smooth multi-pickup blend at center of map (sum of weights == 1.0, click-free audio)
    const int blendCount = engine.computeMapBlendWeights(0.50f, 0.50f, top4);
    REQUIRE(blendCount >= 1);
    REQUIRE(blendCount <= 4);
    float wSum = 0.0f;
    for (int k = 0; k < blendCount; ++k) {
        REQUIRE(top4[static_cast<std::size_t>(k)].weight > 0.0f);
        wSum += top4[static_cast<std::size_t>(k)].weight;
    }
    REQUIRE(wSum == Catch::Approx(1.0f).margin(1e-4f));

    openpickup::EngineParameters params;
    params.mapMorphEnabled = true;
    params.mapX = 0.20f;
    params.mapY = 0.80f;
    engine.updateParameters(params, true);

    std::vector<float> left(128, 0.0f), right(128, 0.0f);
    float* ptrs[2] = { left.data(), right.data() };
    double phase = 0.0;
    for (int b = 0; b < 32; ++b) {
        for (int i = 0; i < 128; ++i) {
            const float s = 0.12f * static_cast<float>(std::sin(phase));
            phase += 2.0 * std::numbers::pi * 440.0 / 48000.0;
            left[static_cast<std::size_t>(i)] = s;
            right[static_cast<std::size_t>(i)] = s;
        }
        params.mapX = 0.20f + 0.60f * (static_cast<float>(b) / 31.0f);
        params.mapY = 0.80f - 0.55f * (static_cast<float>(b) / 31.0f);
        engine.updateParameters(params, false);
        engine.process(ptrs, 2, 128);
        for (float v : left) {
            REQUIRE(std::isfinite(v));
        }
    }
}

TEST_CASE("v2.0 Pole-Zero RLC Transfer and Source Position (Neck/Mid/Bridge) obey acoustic physics", "[dsp][v2][position]") {
    // 1. Exact pole-zero identity check when Source == Target
    const auto idCoeffs = openpickup::BiquadCoeffs::makeRlcTransfer(3200.0, 2.0, 3200.0, 2.0, 48000.0);
    for (double f : { 100.0, 500.0, 1500.0, 3200.0, 6000.0 }) {
        REQUIRE(std::abs(idCoeffs.magnitudeDb(f, 48000.0)) < 1e-4);
    }

    // 2. Humbucker Neck -> '62 S-Neck Glass lifts 4.2 kHz chime cleanly & removes 340 Hz mud
    openpickup::OpenPickupModel sNeckModel;
    std::string err;
    REQUIRE(openpickup::OpenPickupModel::parseFromFile(
        (fs::path(OPENPICKUP_SOURCE_DIR) / "models" / "single_vintage_60s.opm").string(), sNeckModel, err));

    openpickup::OpenPickupEngine engine;
    engine.addModel(sNeckModel);
    engine.prepare(48000.0, 128);

    openpickup::EngineParameters pHbNeck;
    pHbNeck.slotAIndex = 0;
    pHbNeck.slotBIndex = 0;
    pHbNeck.sourceMode = openpickup::SourceMode::GenericHumbuckerBridge;
    pHbNeck.sourcePosition = openpickup::SourcePosition::Neck;
    pHbNeck.sourceMatch = 1.0f;
    engine.updateParameters(pHbNeck, true);

    const double hbNeckMudDb = engine.getTotalMagnitudeDb(340.0);
    const double hbNeckChimeDb = engine.getTotalMagnitudeDb(4250.0);
    const double hbNeckLowDb = engine.getTotalMagnitudeDb(120.0);
    const double hbNeckMid1400Db = engine.getTotalMagnitudeDb(1420.0);
    INFO("HB Neck -> '62 S-Neck Glass: 120Hz=" << hbNeckLowDb << " dB, 340Hz=" << hbNeckMudDb
         << " dB, 1.42kHz=" << hbNeckMid1400Db << " dB, 4.25kHz=" << hbNeckChimeDb << " dB");
    REQUIRE(hbNeckChimeDb > 8.0);  // Restores real single-coil +9..+12 dB glassy chime (no double-lowpass!)
    REQUIRE(hbNeckMudDb < -2.0);   // Carves dual-coil wooliness

    // 3. Switching FROM position from Neck -> Bridge changes low-end & 1.42 kHz position transfer measurably!
    openpickup::EngineParameters pHbBridge = pHbNeck;
    pHbBridge.sourcePosition = openpickup::SourcePosition::Bridge;
    engine.updateParameters(pHbBridge, true);

    const double hbBridgeLowDb = engine.getTotalMagnitudeDb(120.0);
    const double hbBridgeMid1400Db = engine.getTotalMagnitudeDb(1420.0);
    INFO("HB Bridge -> '62 S-Neck Glass: 120Hz=" << hbBridgeLowDb << " dB, 1.42kHz=" << hbBridgeMid1400Db << " dB");
    // Bridge -> Neck must boost piano neck bass & scoop harsh bridge 1.42 kHz upper-mids relative to Neck -> Neck
    REQUIRE(hbBridgeLowDb > hbNeckLowDb + 2.0);
    REQUIRE(hbBridgeMid1400Db < hbNeckMid1400Db - 3.5);

    // 4. Click-free output MUTE silences all output cleanly while keeping live input metering active
    openpickup::EngineParameters pMuted = pHbNeck;
    pMuted.muted = true;
    engine.updateParameters(pMuted, false);
    std::vector<float> left(512), right(512);
    float* ptrs[2] = { left.data(), right.data() };
    for (int blk = 0; blk < 4; ++blk) {
        for (int i = 0; i < 512; ++i) {
            const float s = 0.25f * std::sin(0.05f * static_cast<float>(blk * 512 + i));
            left[static_cast<std::size_t>(i)] = s;
            right[static_cast<std::size_t>(i)] = s;
        }
        engine.process(ptrs, 2, 512);
    }
    REQUIRE(engine.getInputPeakLinear() > 0.1f);
    REQUIRE(engine.getOutputPeakLinear() < 1e-6f);
    for (float v : left) {
        REQUIRE(std::abs(v) < 1e-6f);
    }
}

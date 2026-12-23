#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <fstream>
#include <string>
#include <vector>

#include <RTNeural/RTNeural.h>

#include "dsp_core/NeuralResidual.h"
#include "dsp_core/OpenPickupModel.h"
#include "dsp_core/PickupPhysicalDSP.h"

namespace {

double computeSnrDb(const std::vector<float>& ref, const std::vector<float>& actual) {
    double sigEnergy = 0.0;
    double errEnergy = 0.0;
    for (std::size_t i = 0; i < ref.size(); ++i) {
        const double r = static_cast<double>(ref[i]);
        const double e = r - static_cast<double>(actual[i]);
        sigEnergy += r * r;
        errEnergy += e * e;
    }
    return 10.0 * std::log10((sigEnergy + 1e-18) / (errEnergy + 1e-18));
}

double computeMse(const std::vector<float>& ref, const std::vector<float>& actual) {
    double err = 0.0;
    for (std::size_t i = 0; i < ref.size(); ++i) {
        const double d = static_cast<double>(ref[i]) - static_cast<double>(actual[i]);
        err += d * d;
    }
    return err / static_cast<double>(ref.size());
}

} // namespace

TEST_CASE("C++20 Method A and Method C match Python reference outputs at >85 dB SNR (Gate 2)", "[parity][gate2]") {
    const std::string fixturePath = std::string(OPENPICKUP_SOURCE_DIR) + "/tests/fixtures/parity_reference.json";
    const std::string modelPath = std::string(OPENPICKUP_SOURCE_DIR) + "/models/single_vintage_60s.opm";

    std::ifstream ifs(fixturePath);
    REQUIRE(ifs.is_open());
    const auto fixture = nlohmann::json::parse(ifs);

    const double sr = fixture["sample_rate"].get<double>();
    const auto input = fixture["input"].get<std::vector<float>>();
    const auto expectedA = fixture["expected_method_a"].get<std::vector<float>>();
    const auto expectedC = fixture["expected_method_c"].get<std::vector<float>>();
    REQUIRE(input.size() == expectedA.size());
    REQUIRE(input.size() == expectedC.size());

    openpickup::OpenPickupModel model;
    std::string err;
    REQUIRE(openpickup::OpenPickupModel::parseFromFile(modelPath, model, err));
    REQUIRE(model.hasNeuralResidual);

    // 1. Method A parity
    openpickup::PickupPhysicalDSP dsp;
    dsp.prepare(sr);
    openpickup::CircuitParams circuit;
    dsp.setParameters(model.pickup, circuit, true);

    std::vector<float> actualA = input;
    float* chA[1] = { actualA.data() };
    dsp.process(chA, 1, static_cast<int>(actualA.size()));

    const double snrA = computeSnrDb(expectedA, actualA);
    const double mseA = computeMse(expectedA, actualA);
    INFO("Method A Python vs C++20 SNR = " << snrA << " dB, MSE = " << mseA);
    REQUIRE(snrA > 85.0);
    REQUIRE(mseA < 1e-8);

    // 2. Method C (Hybrid DSP + RTNeural GRU-16) parity
    openpickup::NeuralResidual neural;
    neural.prepare(sr);
    REQUIRE(neural.loadWeightsFromJson(model.neuralJsonText, err));
    neural.setNeuralMix(1.0f, true);

    // Note: first block triggers atomic swap with 8 ms fade-in; snap fade by feeding
    // a tiny 0-sample swap or warming cleanly: test exact parity after reset.
    // Wait: let's verify load+swap directly on a zero-length swap call then reset!
    float dummy = 0.0f;
    const float* dummyIn[1] = { &dummy };
    float* dummyOut[1] = { &dummy };
    // Prime swap fade (10 ms of zeros = 480 samples) then reset GRU hidden state
    std::vector<float> primeZeros(512, 0.0f);
    const float* primeIn[1] = { primeZeros.data() };
    float* primeOut[1] = { primeZeros.data() };
    neural.processInPlace(primeIn, primeOut, 1, static_cast<int>(primeZeros.size()));
    neural.reset();

    std::vector<float> actualC = actualA;
    const float* xIn[1] = { input.data() };
    float* yOut[1] = { actualC.data() };
    neural.processInPlace(xIn, yOut, 1, static_cast<int>(actualC.size()));

    const double snrC = computeSnrDb(expectedC, actualC);
    const double mseC = computeMse(expectedC, actualC);
    INFO("Method C (RTNeural GRU-16) Python vs C++20 SNR = " << snrC << " dB, MSE = " << mseC);
    INFO("Sample[0] expA=" << expectedA[0] << " expC=" << expectedC[0] << " actC=" << actualC[0]);
    INFO("Sample[10] expA=" << expectedA[10] << " expC=" << expectedC[10] << " actC=" << actualC[10]);
    INFO("Sample[50] expA=" << expectedA[50] << " expC=" << expectedC[50] << " actC=" << actualC[50]);
    INFO("Sample[100] expA=" << expectedA[100] << " expC=" << expectedC[100] << " actC=" << actualC[100]);
    REQUIRE(snrC > 85.0);
    REQUIRE(mseC < 1e-8);
}

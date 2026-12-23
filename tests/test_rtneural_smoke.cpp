#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

#include "dsp_core/NeuralSmokeTest.h"

TEST_CASE("RTNeural compile-time model produces finite, deterministic, zero-latency output", "[dsp][rtneural]") {
    openpickup::NeuralSmokeTest neural;
    neural.prepare();

    REQUIRE(neural.getLatencySamples() == 0);

    std::vector<float> firstPass(128);
    std::vector<float> secondPass(128);
    for (std::size_t i = 0; i < firstPass.size(); ++i) {
        const float val = 0.5f * std::sin(0.1f * static_cast<float>(i));
        firstPass[i] = val;
        secondPass[i] = val;
    }

    neural.processBlock(firstPass.data(), static_cast<int>(firstPass.size()));
    neural.reset();
    neural.processBlock(secondPass.data(), static_cast<int>(secondPass.size()));

    float maxAbs = 0.0f;
    for (std::size_t i = 0; i < firstPass.size(); ++i) {
        REQUIRE(std::isfinite(firstPass[i]));
        REQUIRE(firstPass[i] == Catch::Approx(secondPass[i]).margin(1e-6f));
        maxAbs = std::max(maxAbs, std::abs(firstPass[i]));
    }

    REQUIRE(maxAbs > 1e-4f);
    REQUIRE(maxAbs < 5.0f);
}

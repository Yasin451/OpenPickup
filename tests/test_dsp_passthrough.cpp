#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <vector>

#include "dsp_core/PassThroughEngine.h"

TEST_CASE("PassThroughEngine is zero latency and bit-exact at unity gain", "[dsp][passthrough]") {
    openpickup::PassThroughEngine engine;
    engine.prepare(48000.0, 256);

    REQUIRE(engine.getLatencySamples() == 0);

    std::vector<float> left(256);
    std::vector<float> right(256);
    for (std::size_t i = 0; i < left.size(); ++i) {
        left[i] = std::sin(0.05f * static_cast<float>(i));
        right[i] = std::cos(0.07f * static_cast<float>(i));
    }

    const auto expectedLeft = left;
    const auto expectedRight = right;

    std::array<float*, 2> ptrs{ left.data(), right.data() };
    engine.process(ptrs.data(), 2, static_cast<int>(left.size()));

    for (std::size_t i = 0; i < left.size(); ++i) {
        REQUIRE(left[i] == expectedLeft[i]);
        REQUIRE(right[i] == expectedRight[i]);
    }
}

TEST_CASE("PassThroughEngine applies smoothed gain and bypass consistently across sample rates", "[dsp][smoothing]") {
    const std::array<double, 4> sampleRates{ 44100.0, 48000.0, 88200.0, 96000.0 };

    for (double sr : sampleRates) {
        openpickup::PassThroughEngine engine;
        engine.prepare(sr, 512);
        engine.setOutputGainDb(-6.0f);

        // Process 25 ms so the 10 ms smoothing ramp settles completely.
        const int settleSamples = static_cast<int>(sr * 0.025);
        std::vector<float> mono(static_cast<std::size_t>(settleSamples), 1.0f);
        float* channels[1] = { mono.data() };
        engine.process(channels, 1, settleSamples);

        const float expectedGain = std::pow(10.0f, -6.0f / 20.0f);
        REQUIRE(mono.back() == Catch::Approx(expectedGain).margin(1e-5f));

        // Engage bypass and verify smooth return to unity gain.
        engine.setBypassed(true);
        std::fill(mono.begin(), mono.end(), 1.0f);
        engine.process(channels, 1, settleSamples);

        REQUIRE(mono.back() == Catch::Approx(1.0f).margin(1e-5f));
    }
}

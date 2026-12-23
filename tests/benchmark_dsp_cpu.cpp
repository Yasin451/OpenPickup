#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <string>
#include <vector>

#include "dsp_core/OpenPickupEngine.h"
#include "dsp_core/OpenPickupModel.h"

int main() {
    constexpr double kSampleRate = 48000.0;
    constexpr int kBlockSize = 128;
    constexpr int kTotalBlocks = 3750; // 10 seconds of audio at 48 kHz
    constexpr double kBlockBudgetUs = (static_cast<double>(kBlockSize) / kSampleRate) * 1e6; // 2666.67 us

    openpickup::OpenPickupModel modelA, modelB;
    std::string err;
    if (!openpickup::OpenPickupModel::parseFromFile(
            std::string(OPENPICKUP_SOURCE_DIR) + "/models/single_vintage_60s.opm", modelA, err) ||
        !openpickup::OpenPickupModel::parseFromFile(
            std::string(OPENPICKUP_SOURCE_DIR) + "/models/acoustic_dreadnought.opm", modelB, err)) {
        std::cerr << "Failed to load models: " << err << "\n";
        return 1;
    }

    auto runScenario = [&](const char* label, float neuralMix, float bodyMix, bool silence) {
        openpickup::OpenPickupEngine engine;
        engine.addModel(modelA);
        engine.addModel(modelB);
        engine.prepare(kSampleRate, kBlockSize);
        engine.syncNeuralWeightsForSelection(0, 1, 0.0f);

        openpickup::EngineParameters p;
        p.slotAIndex = 0;
        p.slotBIndex = 1;
        p.morphX = 0.25f;
        p.sourceMode = openpickup::SourceMode::GenericHumbuckerBridge;
        p.sourceMatch = 1.0f;
        p.neuralMix = neuralMix;
        p.bodyResonance = bodyMix;
        engine.updateParameters(p, true);

        std::vector<float> left(kBlockSize, 0.0f);
        std::vector<float> right(kBlockSize, 0.0f);
        float* ptrs[2] = { left.data(), right.data() };

        // Warmup (500 ms so idle sleep settles for silence case)
        for (int b = 0; b < 200; ++b) {
            if (!silence) {
                for (int i = 0; i < kBlockSize; ++i) {
                    const float s = 0.12f * std::sin(0.05f * static_cast<float>(b * kBlockSize + i));
                    left[static_cast<std::size_t>(i)] = s;
                    right[static_cast<std::size_t>(i)] = s;
                }
            } else {
                std::fill(left.begin(), left.end(), 0.0f);
                std::fill(right.begin(), right.end(), 0.0f);
            }
            engine.process(ptrs, 2, kBlockSize);
        }

        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < kTotalBlocks; ++b) {
            if (!silence) {
                for (int i = 0; i < kBlockSize; ++i) {
                    const float s = 0.12f * std::sin(0.05f * static_cast<float>(b * kBlockSize + i));
                    left[static_cast<std::size_t>(i)] = s;
                    right[static_cast<std::size_t>(i)] = s;
                }
            } else {
                std::fill(left.begin(), left.end(), 0.0f);
                std::fill(right.begin(), right.end(), 0.0f);
            }
            engine.process(ptrs, 2, kBlockSize);
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double totalUs = std::chrono::duration<double, std::micro>(t1 - t0).count();
        const double avgBlockUs = totalUs / static_cast<double>(kTotalBlocks);
        const double cpuPct = (avgBlockUs / kBlockBudgetUs) * 100.0;
        const double realtimeFactor = kBlockBudgetUs / std::max(avgBlockUs, 1e-6);

        std::cout << std::left << std::setw(42) << label
                  << " | avg=" << std::fixed << std::setprecision(2) << std::setw(7) << avgBlockUs << " us/blk"
                  << " | CPU=" << std::setw(5) << cpuPct << "%"
                  << " | RT=" << std::setprecision(1) << realtimeFactor << "x"
                  << " | idle=" << (engine.isIdleSleeping() ? "YES" : "NO")
                  << "\n";
    };

    std::cout << "=== OpenPickup C++20 Single-Core CPU Benchmark (48 kHz, 128 samples, Stereo) ===\n";
    std::cout << "Real-time block budget: " << std::fixed << std::setprecision(2) << kBlockBudgetUs << " us\n\n";
    runScenario("Pure DSP (Method A, Neural=0%, Solid)", 0.0f, 0.0f, false);
    runScenario("Hybrid DSP + RTNeural GRU-16 (Solid)", 1.0f, 0.0f, false);
    runScenario("Full Chain (Neutralizer+GRU-16+Body)", 1.0f, 0.7f, false);
    runScenario("Smart Idle Sleep (Silence < -84 dBFS)", 1.0f, 0.7f, true);
    return 0;
}

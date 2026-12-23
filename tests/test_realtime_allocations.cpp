#include <catch2/catch_test_macros.hpp>

#include <array>
#include <atomic>
#include <cstdlib>
#include <new>
#include <string>
#include <vector>

#include "dsp_core/NeuralSmokeTest.h"
#include "dsp_core/OpenPickupEngine.h"
#include "dsp_core/OpenPickupModel.h"
#include "dsp_core/PassThroughEngine.h"

namespace {

thread_local bool g_trackAllocations = false;
std::atomic<std::size_t> g_allocationCount{ 0 };

struct ScopedAllocationTracker {
    ScopedAllocationTracker() noexcept {
        g_allocationCount.store(0, std::memory_order_relaxed);
        g_trackAllocations = true;
    }
    ~ScopedAllocationTracker() noexcept {
        g_trackAllocations = false;
    }
    [[nodiscard]] std::size_t count() const noexcept {
        return g_allocationCount.load(std::memory_order_relaxed);
    }
};

void* trackedAlloc(std::size_t size) {
    if (g_trackAllocations) {
        g_allocationCount.fetch_add(1, std::memory_order_relaxed);
    }
    if (void* ptr = std::malloc(size == 0 ? 1 : size)) {
        return ptr;
    }
    throw std::bad_alloc();
}

void* trackedAlignedAlloc(std::size_t size, std::size_t alignment) {
    if (g_trackAllocations) {
        g_allocationCount.fetch_add(1, std::memory_order_relaxed);
    }
#if defined(_MSC_VER)
    if (void* ptr = _aligned_malloc(size == 0 ? alignment : size, alignment)) {
        return ptr;
    }
#else
    const std::size_t padded = ((size + alignment - 1) / alignment) * alignment;
    if (void* ptr = std::aligned_alloc(alignment, padded == 0 ? alignment : padded)) {
        return ptr;
    }
#endif
    throw std::bad_alloc();
}

} // namespace

void* operator new(std::size_t size) { return trackedAlloc(size); }
void* operator new[](std::size_t size) { return trackedAlloc(size); }
void* operator new(std::size_t size, std::align_val_t alignment) {
    return trackedAlignedAlloc(size, static_cast<std::size_t>(alignment));
}
void* operator new[](std::size_t size, std::align_val_t alignment) {
    return trackedAlignedAlloc(size, static_cast<std::size_t>(alignment));
}
void operator delete(void* ptr) noexcept { std::free(ptr); }
void operator delete[](void* ptr) noexcept { std::free(ptr); }
void operator delete(void* ptr, std::size_t) noexcept { std::free(ptr); }
void operator delete[](void* ptr, std::size_t) noexcept { std::free(ptr); }
void operator delete(void* ptr, std::align_val_t) noexcept {
#if defined(_MSC_VER)
    _aligned_free(ptr);
#else
    std::free(ptr);
#endif
}
void operator delete[](void* ptr, std::align_val_t) noexcept {
#if defined(_MSC_VER)
    _aligned_free(ptr);
#else
    std::free(ptr);
#endif
}
void operator delete(void* ptr, std::size_t, std::align_val_t) noexcept {
#if defined(_MSC_VER)
    _aligned_free(ptr);
#else
    std::free(ptr);
#endif
}
void operator delete[](void* ptr, std::size_t, std::align_val_t) noexcept {
#if defined(_MSC_VER)
    _aligned_free(ptr);
#else
    std::free(ptr);
#endif
}

TEST_CASE("Audio-thread processing performs zero heap allocations (Full OpenPickupEngine Gate 2)", "[realtime][alloc][gate2]") {
    constexpr int kBlockSize = 128;
    std::vector<float> left(kBlockSize, 0.15f);
    std::vector<float> right(kBlockSize, -0.15f);
    std::array<float*, 2> channels{ left.data(), right.data() };

    openpickup::PassThroughEngine passEngine;
    passEngine.prepare(48000.0, kBlockSize);

    openpickup::NeuralSmokeTest neuralSmoke;
    neuralSmoke.prepare();

    // Load real .opm models (with GRU-16 weights + acoustic body resonator + 2D Map coords)
    openpickup::OpenPickupModel mA, mB;
    std::string err;
    REQUIRE(openpickup::OpenPickupModel::parseFromFile(
        std::string(OPENPICKUP_SOURCE_DIR) + "/models/single_vintage_60s.opm", mA, err));
    REQUIRE(openpickup::OpenPickupModel::parseFromFile(
        std::string(OPENPICKUP_SOURCE_DIR) + "/models/acoustic_dreadnought.opm", mB, err));

    openpickup::OpenPickupEngine fullEngine;
    fullEngine.addModel(mA);
    fullEngine.addModel(mB);
    fullEngine.prepare(48000.0, kBlockSize);
    fullEngine.syncNeuralWeightsForSelection(0, 1, 0.0f);

    openpickup::EngineParameters params;
    params.slotAIndex = 0;
    params.slotBIndex = 1;
    params.sourceMode = openpickup::SourceMode::GenericHumbuckerBridge;
    params.sourceMatch = 0.85f;
    params.neuralMix = 1.0f;
    params.bodyResonance = 0.6f;
    fullEngine.updateParameters(params, true);
    fullEngine.calibration().startCalibrationCapture();

    std::size_t passAllocs = 0;
    std::size_t smokeAllocs = 0;
    std::size_t fullAllocs = 0;

    {
        ScopedAllocationTracker tracker;
        for (int block = 0; block < 16; ++block) {
            passEngine.setOutputGainDb(block % 2 == 0 ? -3.0f : 3.0f);
            passEngine.setBypassed(block == 8);
            passEngine.process(channels.data(), 2, kBlockSize);
        }
        passAllocs = tracker.count();
    }

    {
        ScopedAllocationTracker tracker;
        for (int block = 0; block < 16; ++block) {
            neuralSmoke.processBlock(left.data(), kBlockSize);
        }
        smokeAllocs = tracker.count();
    }

    {
        ScopedAllocationTracker tracker;
        for (int block = 0; block < 32; ++block) {
            params.mapMorphEnabled = (block >= 16);
            params.mapX = static_cast<float>(block) / 31.0f;
            params.mapY = 1.0f - static_cast<float>(block) / 31.0f;
            params.morphX = static_cast<float>(block) / 31.0f;
            params.morphY = (block % 2 == 0) ? -0.4f : 0.4f;
            params.sourcePosition = static_cast<openpickup::SourcePosition>(block % 3);
            params.customLowDb = (block % 3 == 0) ? 2.0f : -1.5f;
            params.virtualTone = 0.5f + 0.5f * (static_cast<float>(block) / 31.0f);
            params.bypassed = (block == 20);
            fullEngine.updateParameters(params, false);
            fullEngine.process(channels.data(), 2, kBlockSize);
        }
        fullAllocs = tracker.count();
    }

    REQUIRE(passAllocs == 0);
    REQUIRE(smokeAllocs == 0);
    REQUIRE(fullAllocs == 0);
}

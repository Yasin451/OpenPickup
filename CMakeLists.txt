cmake_minimum_required(VERSION 3.24)

project(OpenPickup
    VERSION 0.1.0
    DESCRIPTION "Open-source adaptive guitar pickup and body modeling audio plugin"
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(OPENPICKUP_BUILD_TESTS "Build OpenPickup Catch2 unit and realtime tests" ON)
# RTNeural backend: EIGEN provides vectorized SIMD with bit-exact Python<->C++20 parity (>130 dB SNR).
# (STL is also supported as a fallback; xsimd has an upstream out-of-bounds kernel_mat_mul read for in_size=2.)
set(OPENPICKUP_RTNEURAL_BACKEND "EIGEN" CACHE STRING "RTNeural backend: EIGEN or STL")

include(FetchContent)

# ---------------------------------------------------------------------------
# 1. JUCE 8 (GPLv3) — pinned to latest verified 8.0.x release tag
# ---------------------------------------------------------------------------
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.18-security
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

# ---------------------------------------------------------------------------
# 2. clap-juce-extensions (MIT) — includes clap and clap-helpers submodules
# ---------------------------------------------------------------------------
FetchContent_Declare(
    clap-juce-extensions
    GIT_REPOSITORY         https://github.com/free-audio/clap-juce-extensions.git
    GIT_TAG                cacbc07d54a86f35c2c4430ab37cdb57b6b746da
    GIT_SUBMODULES_RECURSE TRUE
)
FetchContent_MakeAvailable(clap-juce-extensions)

# ---------------------------------------------------------------------------
# 3. RTNeural (BSD-3-Clause) — zero-allocation real-time neural inference
# ---------------------------------------------------------------------------
set(BUILD_TESTS OFF CACHE BOOL "Disable RTNeural tests" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "Disable RTNeural examples" FORCE)
if(OPENPICKUP_RTNEURAL_BACKEND STREQUAL "EIGEN")
    set(RTNEURAL_EIGEN ON CACHE BOOL "Use RTNeural with Eigen SIMD backend" FORCE)
    set(RTNEURAL_STL OFF CACHE BOOL "Disable RTNeural STL backend" FORCE)
    set(RTNEURAL_XSIMD OFF CACHE BOOL "Disable RTNeural xsimd backend" FORCE)
else()
    set(RTNEURAL_EIGEN OFF CACHE BOOL "Disable RTNeural Eigen backend" FORCE)
    set(RTNEURAL_STL ON CACHE BOOL "Use RTNeural with STL backend" FORCE)
    set(RTNEURAL_XSIMD OFF CACHE BOOL "Disable RTNeural xsimd backend" FORCE)
endif()

FetchContent_Declare(
    RTNeural
    GIT_REPOSITORY         https://github.com/jatinchowdhury18/RTNeural.git
    GIT_TAG                197ff7c8bc7cef91b465c80c847f1aad475db901
    GIT_SUBMODULES_RECURSE TRUE
)
FetchContent_MakeAvailable(RTNeural)

# ---------------------------------------------------------------------------
# 4. Project Modules
# ---------------------------------------------------------------------------
add_subdirectory(dsp_core)
add_subdirectory(plugin)

# ---------------------------------------------------------------------------
# 5. Catch2 Unit & Real-Time Safety Tests
# ---------------------------------------------------------------------------
if(OPENPICKUP_BUILD_TESTS)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG        v3.16.1
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(Catch2)

    include(CTest)
    enable_testing()
    add_subdirectory(tests)
endif()

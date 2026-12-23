add_executable(open_pickup_tests
    test_dsp_passthrough.cpp
    test_realtime_allocations.cpp
    test_rtneural_smoke.cpp
    test_python_cpp_parity.cpp
    test_engine_and_models.cpp
)

target_compile_definitions(open_pickup_tests
    PRIVATE
        OPENPICKUP_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

target_link_libraries(open_pickup_tests
    PRIVATE
        open_pickup_dsp
        Catch2::Catch2WithMain
)

target_compile_features(open_pickup_tests PRIVATE cxx_std_20)

include(Catch)
catch_discover_tests(open_pickup_tests)

add_executable(open_pickup_cpu_bench
    benchmark_dsp_cpu.cpp
)

target_compile_definitions(open_pickup_cpu_bench
    PRIVATE
        OPENPICKUP_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

target_link_libraries(open_pickup_cpu_bench
    PRIVATE
        open_pickup_dsp
)

target_compile_features(open_pickup_cpu_bench PRIVATE cxx_std_20)

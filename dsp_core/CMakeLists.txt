add_library(open_pickup_dsp STATIC
    Biquad.h
    Smoother.h
    PassThroughEngine.h
    PassThroughEngine.cpp
    NeuralSmokeTest.h
    NeuralSmokeTest.cpp
    OpenPickupModel.h
    OpenPickupModel.cpp
    BodyResonator.h
    BodyResonator.cpp
    PickupPhysicalDSP.h
    PickupPhysicalDSP.cpp
    NeuralResidual.h
    NeuralResidual.cpp
    CalibrationEngine.h
    CalibrationEngine.cpp
    OpenPickupEngine.h
    OpenPickupEngine.cpp
)

target_include_directories(open_pickup_dsp
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/..
)

target_link_libraries(open_pickup_dsp
    PUBLIC
        RTNeural
)

target_compile_features(open_pickup_dsp PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(open_pickup_dsp PRIVATE /W4 /permissive-)
else()
    target_compile_options(open_pickup_dsp PRIVATE -Wall -Wextra -Wpedantic)
endif()

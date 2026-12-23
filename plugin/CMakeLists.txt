set(OPENPICKUP_PLUGIN_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND OPENPICKUP_PLUGIN_FORMATS AU)
endif()

# Embed all 21 trademark-clean .opm models directly into the plugin binary
# 0..8: Single-Coil & P90 (9) | 9..17: Humbucker (9) | 18..20: Acoustic & Piezo (3)
juce_add_binary_data(OpenPickupModels
    NAMESPACE openpickup_models
    HEADER_NAME OpenPickupModelsBinaryData.h
    SOURCES
        ${CMAKE_SOURCE_DIR}/models/single_vintage_60s.opm
        ${CMAKE_SOURCE_DIR}/models/single_hot.opm
        ${CMAKE_SOURCE_DIR}/models/single_modern.opm
        ${CMAKE_SOURCE_DIR}/models/single_active.opm
        ${CMAKE_SOURCE_DIR}/models/single_twang_bridge.opm
        ${CMAKE_SOURCE_DIR}/models/single_twang_neck.opm
        ${CMAKE_SOURCE_DIR}/models/single_neck_mid.opm
        ${CMAKE_SOURCE_DIR}/models/single_bridge_mid.opm
        ${CMAKE_SOURCE_DIR}/models/p90_vintage.opm
        ${CMAKE_SOURCE_DIR}/models/hb_vintage_paf.opm
        ${CMAKE_SOURCE_DIR}/models/hb_classic_rock.opm
        ${CMAKE_SOURCE_DIR}/models/hb_modern_high.opm
        ${CMAKE_SOURCE_DIR}/models/hb_active_ceramic.opm
        ${CMAKE_SOURCE_DIR}/models/hb_dual_rails.opm
        ${CMAKE_SOURCE_DIR}/models/hb_bright_filter.opm
        ${CMAKE_SOURCE_DIR}/models/hb_wide_range.opm
        ${CMAKE_SOURCE_DIR}/models/hb_jazz_warm.opm
        ${CMAKE_SOURCE_DIR}/models/hb_split_coil.opm
        ${CMAKE_SOURCE_DIR}/models/acoustic_dreadnought.opm
        ${CMAKE_SOURCE_DIR}/models/acoustic_studio_mic.opm
        ${CMAKE_SOURCE_DIR}/models/acoustic_piezo.opm
)

# Embed OpenPickup brand emblem & app icon PNG assets directly into the binary
juce_add_binary_data(OpenPickupAssets
    NAMESPACE openpickup_assets
    HEADER_NAME OpenPickupAssetsBinaryData.h
    SOURCES
        ${CMAKE_SOURCE_DIR}/assets/openpickup_mark.png
        ${CMAKE_SOURCE_DIR}/assets/openpickup_app_icon.png
)

# Copy app icon into CMAKE_BINARY_DIR so juceaide handles Unicode workspace paths cleanly on Windows
configure_file(
    "${CMAKE_SOURCE_DIR}/assets/openpickup_app_icon.png"
    "${CMAKE_CURRENT_BINARY_DIR}/openpickup_app_icon.png"
    COPYONLY
)

juce_add_plugin(OpenPickup
    COMPANY_NAME "OpenPickup"
    BUNDLE_ID "org.openpickup.openpickup"
    ICON_BIG "${CMAKE_CURRENT_BINARY_DIR}/openpickup_app_icon.png"
    ICON_SMALL "${CMAKE_CURRENT_BINARY_DIR}/openpickup_app_icon.png"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE OpPk
    PLUGIN_CODE OpPu
    FORMATS ${OPENPICKUP_PLUGIN_FORMATS}
    PRODUCT_NAME "OpenPickup"
    PLUGIN_NAME "OpenPickup"
)

clap_juce_extensions_plugin(
    TARGET OpenPickup
    CLAP_ID "org.openpickup.openpickup"
    CLAP_FEATURES audio-effect equalizer utility
)

target_sources(OpenPickup
    PRIVATE
        PluginProcessor.h
        PluginProcessor.cpp
        PresetManager.h
        PresetManager.cpp
        PluginEditor.h
        PluginEditor.cpp
        ui/OpenPickupLookAndFeel.h
        ui/OpenPickupLookAndFeel.cpp
        ui/IconTileButton.h
        ui/HeroPickupStageComponent.h
        ui/HeroPickupStageComponent.cpp
        ui/PickupMapComponent.h
        ui/PickupMapComponent.cpp
        ui/CustomLabComponent.h
        ui/CustomLabComponent.cpp
        ui/SpectrumCurveComponent.h
        ui/SpectrumCurveComponent.cpp
)

target_compile_definitions(OpenPickup
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
)

# Enable native Windows ASIO (using JUCE 8 bundled open-source ASIO headers) + WASAPI
if(WIN32)
    target_compile_definitions(OpenPickup
        PUBLIC
            JUCE_ASIO=1
            JUCE_WASAPI=1
            JUCE_DIRECTSOUND=1
    )
endif()

# Custom Standalone entry point with 1-click ASIO Settings dialog and live driver readout
if(TARGET OpenPickup_Standalone)
    target_sources(OpenPickup_Standalone PRIVATE StandaloneApp.cpp)
    target_compile_definitions(OpenPickup_Standalone PRIVATE JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)
endif()

target_link_libraries(OpenPickup
    PRIVATE
        OpenPickupModels
        OpenPickupAssets
        open_pickup_dsp
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

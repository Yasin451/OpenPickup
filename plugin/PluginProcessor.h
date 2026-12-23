#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "dsp_core/OpenPickupEngine.h"
#include "plugin/PresetManager.h"

namespace openpickup {

class OpenPickupAudioProcessor final : public juce::AudioProcessor,
                                       private juce::AsyncUpdater {
public:
    OpenPickupAudioProcessor();
    ~OpenPickupAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts_; }
    OpenPickupEngine& getEngine() noexcept { return engine_; }
    const OpenPickupEngine& getEngine() const noexcept { return engine_; }
    PresetManager& getPresetManager() noexcept { return presetManager_; }
    const PresetManager& getPresetManager() const noexcept { return presetManager_; }

    [[nodiscard]] const juce::StringArray& getModelNames() const noexcept { return modelDisplayNames_; }

    // --- .opm Import / Export (JSON schema validated) ---
    bool importOpmFile(const juce::File& file, juce::String& statusOut);
    bool exportCurrentOpmFile(const juce::File& file, bool exportCalibrationOnly, juce::String& statusOut);

    // --- Standalone ASIO / Audio Hardware Bridge (no-op in VST3/CLAP) ---
    void setStandaloneAudioCallbacks(std::function<void()> openSettingsFn,
                                     std::function<juce::String()> statusSummaryFn);
    [[nodiscard]] bool hasStandaloneAudioSettings() const noexcept;
    void openStandaloneAudioSettings();
    [[nodiscard]] juce::String getAudioHardwareStatus() const;

    // --- Parameter IDs ---
    static constexpr const char* kParamBypass = "bypass";
    static constexpr const char* kParamMute = "mute";
    static constexpr const char* kParamSourceMode = "source_mode";
    static constexpr const char* kParamSourcePosition = "source_position";
    static constexpr const char* kParamSourceMatch = "source_match";
    static constexpr const char* kParamSlotA = "slot_a_model";
    static constexpr const char* kParamSlotB = "slot_b_model";
    static constexpr const char* kParamMorphX = "morph_x";
    static constexpr const char* kParamMorphY = "morph_y";
    static constexpr const char* kParamTargetView = "target_view";
    static constexpr const char* kParamMapMorphEnabled = "map_morph_enabled";
    static constexpr const char* kParamMapX = "map_x";
    static constexpr const char* kParamMapY = "map_y";
    static constexpr const char* kParamCustomLowDb = "custom_low_db";
    static constexpr const char* kParamCustomMidDb = "custom_mid_db";
    static constexpr const char* kParamCustomResShift = "custom_res_shift";
    static constexpr const char* kParamNeuralMix = "neural_mix";
    static constexpr const char* kParamBodyResonance = "body_resonance";
    static constexpr const char* kParamVirtualVolume = "virtual_volume";
    static constexpr const char* kParamVirtualTone = "virtual_tone";
    static constexpr const char* kParamPotResistance = "pot_resistance";
    static constexpr const char* kParamCablePf = "cable_pf";
    static constexpr const char* kParamInputTrimDb = "input_trim_db";
    static constexpr const char* kParamNoiseGateDb = "noise_gate_db";
    static constexpr const char* kParamOutputGainDb = "output_gain_db";

private:
    void handleAsyncUpdate() override;
    void loadBuiltInModels();
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout(const juce::StringArray& modelNames);
    EngineParameters readCurrentParameters() const noexcept;

    juce::StringArray modelDisplayNames_;
    OpenPickupEngine engine_;
    juce::AudioProcessorValueTreeState apvts_;
    PresetManager presetManager_;

    // Cached atomic parameter pointers (0 lookups / 0 allocations in processBlock)
    std::atomic<float>* pBypass_ = nullptr;
    std::atomic<float>* pMute_ = nullptr;
    std::atomic<float>* pSourceMode_ = nullptr;
    std::atomic<float>* pSourcePosition_ = nullptr;
    std::atomic<float>* pSourceMatch_ = nullptr;
    std::atomic<float>* pSlotA_ = nullptr;
    std::atomic<float>* pSlotB_ = nullptr;
    std::atomic<float>* pMorphX_ = nullptr;
    std::atomic<float>* pMorphY_ = nullptr;
    std::atomic<float>* pMapMorphEnabled_ = nullptr;
    std::atomic<float>* pMapX_ = nullptr;
    std::atomic<float>* pMapY_ = nullptr;
    std::atomic<float>* pCustomLowDb_ = nullptr;
    std::atomic<float>* pCustomMidDb_ = nullptr;
    std::atomic<float>* pCustomResShift_ = nullptr;
    std::atomic<float>* pNeuralMix_ = nullptr;
    std::atomic<float>* pBodyResonance_ = nullptr;
    std::atomic<float>* pVirtualVolume_ = nullptr;
    std::atomic<float>* pVirtualTone_ = nullptr;
    std::atomic<float>* pPotResistance_ = nullptr;
    std::atomic<float>* pCablePf_ = nullptr;
    std::atomic<float>* pInputTrimDb_ = nullptr;
    std::atomic<float>* pNoiseGateDb_ = nullptr;
    std::atomic<float>* pOutputGainDb_ = nullptr;

    std::atomic<int> lastDominantSlot_{ -1 };
    mutable juce::CriticalSection summaryLock_;

    std::function<void()> openAudioSettingsCallback_;
    std::function<juce::String()> audioHardwareStatusCallback_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OpenPickupAudioProcessor)
};

} // namespace openpickup

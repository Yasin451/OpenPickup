#pragma once

#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>

namespace openpickup {

/**
 * Factory & User Preset Manager for OpenPickup.
 * Stores user presets cleanly as XML `.oppreset` files in `<Documents>/OpenPickup/Presets/`.
 * All disk I/O runs strictly on the message/UI thread (never on the real-time audio thread).
 */
class PresetManager {
public:
    struct FactoryPreset {
        juce::String category;
        juce::String name;
        int sourceMode = 0;       // 0=Default, 1=Humbucker, 3=Single, 4=P90
        int sourcePosition = 0;   // 0=Neck, 1=Mid, 2=Bridge
        float sourceMatch = 100.0f;
        int targetView = 0;       // 0=Single-Coil, 1=Humbucker, 2=Acoustic, 3=Map, 4=Custom
        int slotA = 0;
        float brightness = 0.0f;
        float neuralMix = 100.0f;
        float bodyMix = 0.0f;
        float virtualVolume = 10.0f;
        float virtualTone = 10.0f;
        int potResistance = 0;    // 0=Auto, 1=250k, 2=500k, 3=1M
        float cablePf = 450.0f;
        float customLowDb = 0.0f;
        float customMidDb = 0.0f;
        float customResShift = 0.0f;
        float outputGainDb = 0.0f;
    };

    struct PresetEntry {
        juce::String category;
        juce::String name;
        bool isUser = false;
        int factoryIndex = -1;
        juce::File file;
    };

    explicit PresetManager(juce::AudioProcessorValueTreeState& apvts);

    void refreshUserPresets();

    [[nodiscard]] int getNumPresets() const noexcept { return static_cast<int>(entries_.size()); }
    [[nodiscard]] int getNumFactoryPresets() const noexcept { return static_cast<int>(factoryPresets_.size()); }
    [[nodiscard]] const std::vector<PresetEntry>& getAllPresets() const noexcept { return entries_; }
    [[nodiscard]] const PresetEntry* getPreset(int index) const noexcept;

    [[nodiscard]] int getCurrentPresetIndex() const noexcept { return currentIndex_; }
    [[nodiscard]] juce::String getCurrentPresetName() const;
    [[nodiscard]] bool isCurrentPresetUser() const noexcept;
    [[nodiscard]] bool isModified() const;

    bool loadPreset(int index);
    bool loadFactoryPreset(int factoryIdx);
    void stepPreset(int delta);
    void resetToDefault();

    bool saveUserPreset(const juce::String& name, juce::String& statusOut);
    bool deleteCurrentUserPreset(juce::String& statusOut);

    [[nodiscard]] juce::File getUserPresetsDirectory() const;

    void setCurrentPresetNameFromState(const juce::String& name);

private:
    void buildFactoryPresets();
    void rebuildEntries();
    void applyFactorySpec(const FactoryPreset& fp);
    void captureBaselineSnapshot();

    juce::AudioProcessorValueTreeState& apvts_;
    std::vector<FactoryPreset> factoryPresets_;
    std::vector<PresetEntry> entries_;
    int currentIndex_ = 0;
    juce::String currentName_{ "HB Neck -> '62 S-Neck Glass" };
    juce::String baselineSignature_;
};

} // namespace openpickup

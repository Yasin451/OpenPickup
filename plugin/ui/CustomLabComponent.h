#pragma once

#include <functional>
#include <memory>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/PluginProcessor.h"
#include "plugin/ui/SpectrumCurveComponent.h"

namespace openpickup {

/**
 * Dedicated Modern-Analog Custom Tone Lab Tab.
 * Combines the real-time Frequency Response Analyzer with deep hands-on
 * voicing, virtual guitar circuit, dynamics, 10s calibration, and .opm I/O.
 */
class CustomLabComponent final : public juce::Component {
public:
    explicit CustomLabComponent(OpenPickupAudioProcessor& processor);

    std::function<void()> onImportOpmRequested;
    std::function<void()> onExportOpmRequested;

    void setSampleRate(double sr) noexcept { scope_.setSampleRate(sr); }

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    struct LabKnob {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void initKnob(LabKnob& k,
                  const juce::String& title,
                  const juce::String& paramId,
                  const juce::String& suffix,
                  uint32_t accentCol,
                  bool bipolar = false);

    OpenPickupAudioProcessor& processor_;
    SpectrumCurveComponent scope_;

    // Row 1: Custom Voicing Offsets
    LabKnob lowWarmthKnob_;
    LabKnob midVoicingKnob_;
    LabKnob resShiftKnob_;

    // Row 2: Virtual Guitar Circuit
    juce::Label potLabel_{ {}, "POT OHMS" };
    juce::ComboBox potBox_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> potAttach_;
    LabKnob cablePfKnob_;
    LabKnob sourceMatchKnob_;

    // Row 3: Input / Dynamics / Body
    LabKnob inputTrimKnob_;
    LabKnob noiseGateKnob_;
    LabKnob bodyMixKnob_;

    // Bottom Actions
    juce::TextButton resetCustomBtn_{ "Reset Voicing" };
    juce::TextButton importBtn_{ "Import .opm" };
    juce::TextButton exportBtn_{ "Export .opm" };
};

} // namespace openpickup

#pragma once

#include <array>
#include <memory>
#include <juce_gui_basics/juce_gui_basics.h>

#include "plugin/PluginProcessor.h"
#include "plugin/ui/CustomLabComponent.h"
#include "plugin/ui/HeroPickupStageComponent.h"
#include "plugin/ui/IconTileButton.h"
#include "plugin/ui/OpenPickupLookAndFeel.h"
#include "plugin/ui/PickupMapComponent.h"

namespace openpickup {

class OpenPickupAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                             private juce::Timer {
public:
    explicit OpenPickupAudioProcessorEditor(OpenPickupAudioProcessor& processor);
    ~OpenPickupAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    enum class TargetView : int {
        SingleCoil = 0,
        Humbucker = 1,
        Acoustic = 2,
        PickupMap = 3,
        CustomLab = 4
    };

    struct LabeledKnob {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void initStudioKnob(LabeledKnob& knob,
                        const juce::String& title,
                        const juce::String& paramId,
                        const juce::String& suffix,
                        uint32_t accentCol,
                        bool bipolar = false);

    void initGuitarKnob(LabeledKnob& knob,
                        const juce::String& title,
                        const juce::String& paramId);

    void setSourceModeParam(SourceMode mode);
    void setSourcePositionParam(SourcePosition pos);
    void setTargetView(TargetView view, bool autoSelectFirstModelIfNeeded);
    void selectModelIndex(int modelIdx);
    void showPresetPopupMenu();
    void promptSaveUserPreset();
    void refreshUiFromState();

    void timerCallback() override;
    void openImportDialog();
    void openExportDialog();

    OpenPickupAudioProcessor& processor_;
    OpenPickupLookAndFeel lookAndFeel_;
    juce::Image headerLogoMark_;

    // --- Band 1: Top Header Bar (Power, Logo, Preset Browser, Meters, Mute, ASIO) ---
    PowerLedButton powerButton_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAttach_;

    juce::TextButton prevPresetBtn_{ "<" };
    PresetDisplayButton presetDisplayBtn_;
    juce::TextButton nextPresetBtn_{ ">" };
    juce::TextButton savePresetBtn_{ "Save" };

    HearMyselfLedButton hearMyselfButton_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> muteAttach_;
    juce::TextButton audioAsioBtn_{ "AUDIO / ASIO" };

    // --- Band 2: Full-Width Horizontal FROM (4 Types + Neck/Mid/Bridge) -> TO Signal Routing Bar ---
    std::array<std::unique_ptr<IconTileButton>, 4> fromButtons_;
    std::array<std::unique_ptr<PositionSegmentButton>, 3> posButtons_;
    std::array<std::unique_ptr<IconTileButton>, 5> toButtons_;

    // --- Band 3: Main Middle Stage (Left Smoked Flame-Maple Hero | Right 3x3 Grid, or Panoramic Map/Lab) ---
    HeroPickupStageComponent heroStage_;
    std::array<std::unique_ptr<IconTileButton>, 9> modelTiles_;
    PickupMapComponent pickupMap_;
    CustomLabComponent customLab_;

    // --- Band 4: Full-Width Single-Piece Brushed Titanium Bottom Console Deck ---
    LabeledKnob volumeKnob_;
    LabeledKnob toneKnob_;
    juce::Label potDeckLabel_{ {}, "POT OHMS" };
    juce::ComboBox potDeckBox_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> potDeckAttach_;

    LabeledKnob brightnessKnob_;
    LabeledKnob neuralMixKnob_;
    LabeledKnob outputGainKnob_;

    // --- Band 5: Bottom Engraved Hardware Status Bar ---
    juce::Label audioStatusLabel_{ {}, "DAW Host  |  0.0 ms latency" };
    juce::Label rightStatusLabel_{ {}, "0.0 ms Latency  |  21 Pickup Models" };

    std::unique_ptr<juce::FileChooser> fileChooser_;

    // Cached paint rects
    juce::Rectangle<float> topBarBounds_;
    juce::Rectangle<float> logoMarkBounds_;
    juce::Rectangle<float> oledDisplayBounds_;
    juce::Rectangle<float> meterBounds_;
    juce::Rectangle<float> routingBarBounds_;
    juce::Rectangle<float> posSwitchFrameBounds_;
    float routingArrowX_ = 0.0f;
    float routingFromTagX_ = 0.0f;
    float routingToTagX_ = 0.0f;
    juce::Rectangle<float> modelGridBounds_;
    juce::Rectangle<float> consoleDeckBounds_;
    float consoleDividerX_ = 0.0f;
    juce::Rectangle<float> statusBarBounds_;

    TargetView currentView_ = TargetView::SingleCoil;

    float meterIn_ = 0.0f;
    float meterOut_ = 0.0f;
    bool idleSleeping_ = false;
    bool standaloneAudioVisible_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OpenPickupAudioProcessorEditor)
};

} // namespace openpickup

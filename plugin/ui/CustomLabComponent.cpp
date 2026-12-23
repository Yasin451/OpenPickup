#include "plugin/ui/CustomLabComponent.h"
#include "plugin/ui/OpenPickupLookAndFeel.h"

namespace openpickup {

CustomLabComponent::CustomLabComponent(OpenPickupAudioProcessor& processor)
    : processor_(processor),
      scope_(processor.getEngine()) {
    addAndMakeVisible(scope_);

    initKnob(lowWarmthKnob_, "LOW WARMTH", OpenPickupAudioProcessor::kParamCustomLowDb, " dB",
             ModernAnalogPalette::accentBright, true);
    initKnob(midVoicingKnob_, "MID VOICING", OpenPickupAudioProcessor::kParamCustomMidDb, " dB",
             ModernAnalogPalette::accentBright, true);
    initKnob(resShiftKnob_, "RESONANCE", OpenPickupAudioProcessor::kParamCustomResShift, "%",
             ModernAnalogPalette::accentBright, true);

    potLabel_.setFont(juce::FontOptions(9.2f, juce::Font::bold));
    potLabel_.setColour(juce::Label::textColourId, juce::Colour(ModernAnalogPalette::textSecondary));
    potLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(potLabel_);

    potBox_.addItemList(juce::StringArray{ "Auto (Model)", "250 kOhm", "500 kOhm", "1 MOhm" }, 1);
    addAndMakeVisible(potBox_);
    potAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor_.getAPVTS(), OpenPickupAudioProcessor::kParamPotResistance, potBox_);

    initKnob(cablePfKnob_, "CABLE CAP", OpenPickupAudioProcessor::kParamCablePf, " pF",
             ModernAnalogPalette::platinumIce, false);
    initKnob(sourceMatchKnob_, "SRC MATCH", OpenPickupAudioProcessor::kParamSourceMatch, "%",
             ModernAnalogPalette::warmAmber, false);

    initKnob(inputTrimKnob_, "INPUT TRIM", OpenPickupAudioProcessor::kParamInputTrimDb, " dB",
             ModernAnalogPalette::accentMid, true);
    initKnob(noiseGateKnob_, "NOISE GATE", OpenPickupAudioProcessor::kParamNoiseGateDb, " dB",
             ModernAnalogPalette::textSecondary, false);
    initKnob(bodyMixKnob_, "BODY MIX", OpenPickupAudioProcessor::kParamBodyResonance, "%",
             ModernAnalogPalette::accentBright, false);

    resetCustomBtn_.onClick = [this]() {
        auto& apvts = processor_.getAPVTS();
        for (const char* id : { OpenPickupAudioProcessor::kParamCustomLowDb,
                                OpenPickupAudioProcessor::kParamCustomMidDb,
                                OpenPickupAudioProcessor::kParamCustomResShift }) {
            if (auto* p = apvts.getParameter(id)) {
                p->beginChangeGesture();
                p->setValueNotifyingHost(p->getDefaultValue());
                p->endChangeGesture();
            }
        }
    };
    addAndMakeVisible(resetCustomBtn_);

    importBtn_.onClick = [this]() {
        if (onImportOpmRequested) onImportOpmRequested();
    };
    addAndMakeVisible(importBtn_);

    exportBtn_.onClick = [this]() {
        if (onExportOpmRequested) onExportOpmRequested();
    };
    addAndMakeVisible(exportBtn_);
}

void CustomLabComponent::initKnob(LabKnob& k,
                                  const juce::String& title,
                                  const juce::String& paramId,
                                  const juce::String& suffix,
                                  uint32_t accentCol,
                                  bool bipolar) {
    k.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 15);
    k.slider.setTextValueSuffix(suffix);
    k.slider.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(accentCol));
    k.slider.getProperties().set("knobStyle", "studio");
    k.slider.getProperties().set("bipolar", bipolar);
    addAndMakeVisible(k.slider);

    k.label.setText(title, juce::dontSendNotification);
    k.label.setFont(juce::FontOptions(9.2f, juce::Font::bold));
    k.label.setColour(juce::Label::textColourId, juce::Colour(ModernAnalogPalette::textSecondary));
    k.label.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(k.label);

    k.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor_.getAPVTS(), paramId, k.slider);
}

void CustomLabComponent::paint(juce::Graphics& g) {
    const auto outer = getLocalBounds().toFloat().reduced(2.0f);
    ModernAnalogDraw::drawAnodizedPanel(g, outer, 8.0f, false);

    auto header = outer.reduced(12.0f, 6.0f).removeFromTop(16.0f);
    g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    g.setColour(juce::Colour(ModernAnalogPalette::accentBright));
    g.drawText("CUSTOM TONE LAB  -  VOICING, CIRCUIT & .OPM MODELS", header, juce::Justification::centredLeft);
}

void CustomLabComponent::resized() {
    auto area = getLocalBounds().reduced(10, 8);
    area.removeFromTop(20);

    auto leftCol = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.52f));
    scope_.setBounds(leftCol.reduced(2));

    area.removeFromLeft(10);
    auto rightCol = area;

    auto btnRow = rightCol.removeFromBottom(28);
    const int btnW = (btnRow.getWidth() - 12) / 3;
    resetCustomBtn_.setBounds(btnRow.removeFromLeft(btnW));
    btnRow.removeFromLeft(6);
    importBtn_.setBounds(btnRow.removeFromLeft(btnW));
    btnRow.removeFromLeft(6);
    exportBtn_.setBounds(btnRow);

    rightCol.removeFromBottom(8);

    const int rowH = rightCol.getHeight() / 3;
    auto layoutRow3 = [](juce::Rectangle<int> row, auto&& c0, auto&& c1, auto&& c2) {
        const int cw = row.getWidth() / 3;
        c0(row.removeFromLeft(cw));
        c1(row.removeFromLeft(cw));
        c2(row);
    };
    auto placeKnob = [](LabKnob& k, juce::Rectangle<int> cell) {
        auto padded = cell.reduced(4, 4);
        k.label.setBounds(padded.removeFromTop(14));
        k.slider.setBounds(padded.reduced(2, 1));
    };

    layoutRow3(rightCol.removeFromTop(rowH),
               [&](auto r) { placeKnob(lowWarmthKnob_, r); },
               [&](auto r) { placeKnob(midVoicingKnob_, r); },
               [&](auto r) { placeKnob(resShiftKnob_, r); });

    layoutRow3(rightCol.removeFromTop(rowH),
               [&](auto r) {
                   auto padded = r.reduced(4, 4);
                   potLabel_.setBounds(padded.removeFromTop(14));
                   potBox_.setBounds(padded.reduced(6, 0).withSizeKeepingCentre(padded.getWidth() - 12, 28));
               },
               [&](auto r) { placeKnob(cablePfKnob_, r); },
               [&](auto r) { placeKnob(sourceMatchKnob_, r); });

    layoutRow3(rightCol,
               [&](auto r) { placeKnob(inputTrimKnob_, r); },
               [&](auto r) { placeKnob(noiseGateKnob_, r); },
               [&](auto r) { placeKnob(bodyMixKnob_, r); });
}

} // namespace openpickup

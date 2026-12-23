#include "plugin/PluginEditor.h"
#include "OpenPickupAssetsBinaryData.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace openpickup {

namespace {

constexpr int kSingleStart = 0;
constexpr int kSingleCount = 9;
constexpr int kHumbuckerStart = 9;
constexpr int kHumbuckerCount = 9;
constexpr int kAcousticStart = 18;
constexpr int kAcousticCount = 3;

} // namespace

OpenPickupAudioProcessorEditor::OpenPickupAudioProcessorEditor(OpenPickupAudioProcessor& processor)
    : AudioProcessorEditor(&processor),
      processor_(processor),
      pickupMap_(processor.getEngine(),
                 processor.getAPVTS(),
                 OpenPickupAudioProcessor::kParamMapX,
                 OpenPickupAudioProcessor::kParamMapY),
      customLab_(processor) {
    setLookAndFeel(&lookAndFeel_);
    setResizable(true, true);
    setResizeLimits(940, 610, 1560, 980);

    headerLogoMark_ = juce::ImageCache::getFromMemory(
        openpickup_assets::openpickup_mark_png,
        openpickup_assets::openpickup_mark_pngSize);

    auto& apvts = processor_.getAPVTS();

    // --- Band 1: Top Studio Header Controls (Power, Logo, Preset Browser, Meters, MUTE, ASIO) ---
    powerButton_.setTooltip("Active / True Bypass");
    addAndMakeVisible(powerButton_);
    bypassAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, OpenPickupAudioProcessor::kParamBypass, powerButton_);

    prevPresetBtn_.setTooltip("Previous Preset");
    prevPresetBtn_.onClick = [this]() {
        processor_.getPresetManager().stepPreset(-1);
        refreshUiFromState();
        repaint();
    };
    addAndMakeVisible(prevPresetBtn_);

    presetDisplayBtn_.setTooltip("Click to browse Factory & User Presets");
    presetDisplayBtn_.onClick = [this]() { showPresetPopupMenu(); };
    addAndMakeVisible(presetDisplayBtn_);

    nextPresetBtn_.setTooltip("Next Preset");
    nextPresetBtn_.onClick = [this]() {
        processor_.getPresetManager().stepPreset(1);
        refreshUiFromState();
        repaint();
    };
    addAndMakeVisible(nextPresetBtn_);

    savePresetBtn_.setTooltip("Save current settings as a User Preset");
    savePresetBtn_.onClick = [this]() { promptSaveUserPreset(); };
    addAndMakeVisible(savePresetBtn_);

    standaloneAudioVisible_ = processor_.hasStandaloneAudioSettings();

    hearMyselfButton_.setTooltip("Standalone Monitor: Hear Myself On / Off (hidden in DAW/VST3 mode)");
    addChildComponent(hearMyselfButton_);
    hearMyselfButton_.setVisible(standaloneAudioVisible_);
    muteAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        apvts, OpenPickupAudioProcessor::kParamMute, hearMyselfButton_);

    audioAsioBtn_.setTooltip("Open ASIO / WASAPI Audio Interface Settings");
    audioAsioBtn_.setColour(juce::TextButton::buttonColourId, juce::Colour(ModernAnalogPalette::accentMid));
    audioAsioBtn_.setColour(juce::TextButton::textColourOffId, juce::Colour(ModernAnalogPalette::bgVoid));
    audioAsioBtn_.onClick = [this]() { processor_.openStandaloneAudioSettings(); };
    addChildComponent(audioAsioBtn_);
    audioAsioBtn_.setVisible(standaloneAudioVisible_);

    // --- Band 2: Horizontal FROM (4 Pickup Types + Neck/Mid/Bridge Position) -> TO Signal Routing Strip ---
    struct FromDef {
        const char* title;
        const char* glyph;
        SourceMode mode;
    };
    constexpr std::array<FromDef, 4> kFromDefs{{
        { "Default", "default", SourceMode::DefaultTransparent },
        { "Humbucker", "humbucker", SourceMode::GenericHumbuckerBridge },
        { "Single", "single_vintage_60s", SourceMode::GenericSingleCoil },
        { "P90", "p90_vintage", SourceMode::GenericP90 }
    }};
    for (std::size_t i = 0; i < fromButtons_.size(); ++i) {
        fromButtons_[i] = std::make_unique<IconTileButton>(kFromDefs[i].title, kFromDefs[i].glyph, true);
        const auto mode = kFromDefs[i].mode;
        fromButtons_[i]->onClick = [this, mode]() {
            setSourceModeParam(mode);
        };
        addAndMakeVisible(*fromButtons_[i]);
    }

    constexpr std::array<const char*, 3> kPosLabels{ "NECK", "MID", "BRIDGE" };
    constexpr std::array<SourcePosition, 3> kPosValues{
        SourcePosition::Neck, SourcePosition::Middle, SourcePosition::Bridge
    };
    for (std::size_t i = 0; i < posButtons_.size(); ++i) {
        posButtons_[i] = std::make_unique<PositionSegmentButton>(kPosLabels[i]);
        posButtons_[i]->setTooltip("Select the pickup switch position on your real guitar (Neck / Middle / Bridge)");
        const auto pos = kPosValues[i];
        posButtons_[i]->onClick = [this, pos]() {
            setSourcePositionParam(pos);
        };
        addAndMakeVisible(*posButtons_[i]);
    }

    struct ToDef {
        const char* title;
        const char* glyph;
        TargetView view;
    };
    constexpr std::array<ToDef, 5> kToDefs{{
        { "Single-Coil", "single_vintage_60s", TargetView::SingleCoil },
        { "Humbucker", "humbucker", TargetView::Humbucker },
        { "Acoustic", "acoustic_dreadnought", TargetView::Acoustic },
        { "Pickup Map", "pickup_map", TargetView::PickupMap },
        { "Custom Lab", "custom_lab", TargetView::CustomLab }
    }};
    for (std::size_t i = 0; i < toButtons_.size(); ++i) {
        toButtons_[i] = std::make_unique<IconTileButton>(kToDefs[i].title, kToDefs[i].glyph, true);
        const auto view = kToDefs[i].view;
        toButtons_[i]->onClick = [this, view]() {
            setTargetView(view, true);
        };
        addAndMakeVisible(*toButtons_[i]);
    }

    // --- Band 3: Left Smoked Flame-Maple Hero Stage + Right 3x3 Model Grid + Panoramic Views ---
    addAndMakeVisible(heroStage_);

    for (std::size_t i = 0; i < modelTiles_.size(); ++i) {
        modelTiles_[i] = std::make_unique<IconTileButton>("", "single_vintage_60s", false);
        const int tileSlot = static_cast<int>(i);
        modelTiles_[i]->onClick = [this, tileSlot]() {
            int base = kSingleStart;
            if (currentView_ == TargetView::Humbucker) base = kHumbuckerStart;
            else if (currentView_ == TargetView::Acoustic) base = kAcousticStart;
            selectModelIndex(base + tileSlot);
        };
        addAndMakeVisible(*modelTiles_[i]);
    }

    pickupMap_.onMapTouched = [this]() {
        if (auto* p = processor_.getAPVTS().getParameter(OpenPickupAudioProcessor::kParamMapMorphEnabled)) {
            p->setValueNotifyingHost(1.0f);
        }
        refreshUiFromState();
    };
    addChildComponent(pickupMap_);

    customLab_.onImportOpmRequested = [this]() { openImportDialog(); };
    customLab_.onExportOpmRequested = [this]() { openExportDialog(); };
    addChildComponent(customLab_);

    // --- Band 4: Full-Width Brushed Titanium Bottom Console Deck ---
    initGuitarKnob(volumeKnob_, "VOLUME", OpenPickupAudioProcessor::kParamVirtualVolume);
    initGuitarKnob(toneKnob_, "TONE", OpenPickupAudioProcessor::kParamVirtualTone);

    potDeckLabel_.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    potDeckLabel_.setColour(juce::Label::textColourId, juce::Colour(ModernAnalogPalette::textSecondary));
    potDeckLabel_.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(potDeckLabel_);
    potDeckBox_.addItemList(juce::StringArray{ "Auto (Model)", "250 kOhm", "500 kOhm", "1 MOhm" }, 1);
    addAndMakeVisible(potDeckBox_);
    potDeckAttach_ = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        apvts, OpenPickupAudioProcessor::kParamPotResistance, potDeckBox_);

    initStudioKnob(brightnessKnob_, "BRIGHTNESS", OpenPickupAudioProcessor::kParamMorphY, "%",
                   ModernAnalogPalette::accentBright, true);
    initStudioKnob(neuralMixKnob_, "NEURAL MIX", OpenPickupAudioProcessor::kParamNeuralMix, "%",
                   ModernAnalogPalette::platinumIce, false);
    initStudioKnob(outputGainKnob_, "OUTPUT GAIN", OpenPickupAudioProcessor::kParamOutputGainDb, " dB",
                   ModernAnalogPalette::accentBright, true);
    outputGainKnob_.slider.getProperties().set("bipolarOrigin", 24.0f / 36.0f);

    // --- Band 5: Bottom Hardware Status Bar ---
    audioStatusLabel_.setFont(juce::FontOptions(10.2f, juce::Font::bold));
    audioStatusLabel_.setColour(juce::Label::textColourId, juce::Colour(ModernAnalogPalette::accentBright));
    addAndMakeVisible(audioStatusLabel_);

    rightStatusLabel_.setFont(juce::FontOptions(10.0f));
    rightStatusLabel_.setColour(juce::Label::textColourId, juce::Colour(ModernAnalogPalette::textSecondary));
    rightStatusLabel_.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(rightStatusLabel_);

    refreshUiFromState();
    audioStatusLabel_.setText(processor_.getAudioHardwareStatus(), juce::dontSendNotification);
    setSize(1080, 680);
    startTimerHz(30);
}

OpenPickupAudioProcessorEditor::~OpenPickupAudioProcessorEditor() {
    stopTimer();
    setLookAndFeel(nullptr);
}

void OpenPickupAudioProcessorEditor::initStudioKnob(LabeledKnob& knob,
                                                    const juce::String& title,
                                                    const juce::String& paramId,
                                                    const juce::String& suffix,
                                                    uint32_t accentCol,
                                                    bool bipolar) {
    knob.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 70, 16);
    knob.slider.setTextValueSuffix(suffix);
    knob.slider.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(accentCol));
    knob.slider.getProperties().set("knobStyle", "studio");
    knob.slider.getProperties().set("bipolar", bipolar);
    addAndMakeVisible(knob.slider);

    knob.label.setText(title, juce::dontSendNotification);
    knob.label.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    knob.label.setColour(juce::Label::textColourId, juce::Colour(ModernAnalogPalette::textSecondary));
    knob.label.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(knob.label);

    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor_.getAPVTS(), paramId, knob.slider);
}

void OpenPickupAudioProcessorEditor::initGuitarKnob(LabeledKnob& knob,
                                                    const juce::String& title,
                                                    const juce::String& paramId) {
    knob.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 16);
    knob.slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(ModernAnalogPalette::bgVoid));
    knob.slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(ModernAnalogPalette::borderSubtle));
    knob.slider.getProperties().set("knobStyle", "guitar");
    addAndMakeVisible(knob.slider);

    knob.label.setText(title, juce::dontSendNotification);
    knob.label.setFont(juce::FontOptions(9.8f, juce::Font::bold));
    knob.label.setColour(juce::Label::textColourId, juce::Colour(ModernAnalogPalette::textPrimary));
    knob.label.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(knob.label);

    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor_.getAPVTS(), paramId, knob.slider);
}

void OpenPickupAudioProcessorEditor::setSourceModeParam(SourceMode mode) {
    if (auto* p = processor_.getAPVTS().getParameter(OpenPickupAudioProcessor::kParamSourceMode)) {
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(mode)));
        p->endChangeGesture();
    }
    refreshUiFromState();
}

void OpenPickupAudioProcessorEditor::setSourcePositionParam(SourcePosition pos) {
    if (auto* p = processor_.getAPVTS().getParameter(OpenPickupAudioProcessor::kParamSourcePosition)) {
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(pos)));
        p->endChangeGesture();
    }
    refreshUiFromState();
}

void OpenPickupAudioProcessorEditor::setTargetView(TargetView view, bool autoSelectFirstModelIfNeeded) {
    auto& apvts = processor_.getAPVTS();

    if (auto* pv = apvts.getParameter(OpenPickupAudioProcessor::kParamTargetView)) {
        pv->beginChangeGesture();
        pv->setValueNotifyingHost(pv->convertTo0to1(static_cast<float>(view)));
        pv->endChangeGesture();
    }

    const bool mapOn = (view == TargetView::PickupMap);
    if (auto* pm = apvts.getParameter(OpenPickupAudioProcessor::kParamMapMorphEnabled)) {
        pm->beginChangeGesture();
        pm->setValueNotifyingHost(mapOn ? 1.0f : 0.0f);
        pm->endChangeGesture();
    }

    if (autoSelectFirstModelIfNeeded) {
        const int curIdx = static_cast<int>(std::lround(
            apvts.getRawParameterValue(OpenPickupAudioProcessor::kParamSlotA)->load(std::memory_order_relaxed)));
        if (view == TargetView::SingleCoil && (curIdx < kSingleStart || curIdx >= kSingleStart + kSingleCount)) {
            selectModelIndex(kSingleStart);
        } else if (view == TargetView::Humbucker && (curIdx < kHumbuckerStart || curIdx >= kHumbuckerStart + kHumbuckerCount)) {
            selectModelIndex(kHumbuckerStart);
        } else if (view == TargetView::Acoustic && (curIdx < kAcousticStart || curIdx >= kAcousticStart + kAcousticCount)) {
            selectModelIndex(kAcousticStart);
        }
    }

    currentView_ = view;
    refreshUiFromState();
    resized();
    repaint();
}

void OpenPickupAudioProcessorEditor::selectModelIndex(int modelIdx) {
    const int n = processor_.getEngine().getNumModels();
    if (n <= 0) return;
    const int clamped = std::clamp(modelIdx, 0, n - 1);
    auto& apvts = processor_.getAPVTS();

    if (auto* pMap = apvts.getParameter(OpenPickupAudioProcessor::kParamMapMorphEnabled)) {
        pMap->setValueNotifyingHost(0.0f);
    }
    if (auto* pMx = apvts.getParameter(OpenPickupAudioProcessor::kParamMorphX)) {
        pMx->setValueNotifyingHost(0.0f);
    }
    if (auto* pSlot = apvts.getParameter(OpenPickupAudioProcessor::kParamSlotA)) {
        pSlot->beginChangeGesture();
        pSlot->setValueNotifyingHost(pSlot->convertTo0to1(static_cast<float>(clamped)));
        pSlot->endChangeGesture();
    }
    if (const auto* m = processor_.getEngine().getModel(clamped); m != nullptr && m->showOnMap) {
        if (auto* px = apvts.getParameter(OpenPickupAudioProcessor::kParamMapX)) px->setValueNotifyingHost(m->mapX);
        if (auto* py = apvts.getParameter(OpenPickupAudioProcessor::kParamMapY)) py->setValueNotifyingHost(m->mapY);
    }
    refreshUiFromState();
}

void OpenPickupAudioProcessorEditor::showPresetPopupMenu() {
    auto& pm = processor_.getPresetManager();
    pm.refreshUserPresets();

    juce::PopupMenu menu;
    const int activeIdx = pm.getCurrentPresetIndex();
    const auto& all = pm.getAllPresets();

    // Group Factory Presets cleanly by musical category
    std::vector<juce::String> catOrder;
    std::map<juce::String, juce::PopupMenu> submenus;
    juce::PopupMenu userMenu;
    int userCount = 0;

    for (int i = 0; i < static_cast<int>(all.size()); ++i) {
        const auto& e = all[static_cast<std::size_t>(i)];
        const int itemId = 1000 + i;
        if (e.isUser) {
            userMenu.addItem(itemId, e.name, true, i == activeIdx);
            ++userCount;
        } else {
            if (submenus.find(e.category) == submenus.end()) {
                catOrder.push_back(e.category);
            }
            submenus[e.category].addItem(itemId, e.name, true, i == activeIdx);
        }
    }

    menu.addSectionHeader("FACTORY PRESETS");
    for (const auto& cat : catOrder) {
        menu.addSubMenu(cat, submenus[cat]);
    }

    menu.addSeparator();
    menu.addSectionHeader("USER PRESETS");
    if (userCount > 0) {
        menu.addSubMenu("My Saved Presets (" + juce::String(userCount) + ")", userMenu);
    } else {
        menu.addItem(-1, "(No user presets saved yet)", false, false);
    }

    menu.addSeparator();
    constexpr int kIdSaveAs = 100;
    constexpr int kIdOverwrite = 101;
    constexpr int kIdDelete = 102;
    constexpr int kIdOpenFolder = 103;
    constexpr int kIdResetDefault = 104;

    menu.addItem(kIdSaveAs, "Save Preset As...");
    if (pm.isCurrentPresetUser()) {
        menu.addItem(kIdOverwrite, "Overwrite \"" + pm.getCurrentPresetName() + "\"");
        menu.addItem(kIdDelete, "Delete \"" + pm.getCurrentPresetName() + "\"");
    }
    menu.addItem(kIdOpenFolder, "Open User Presets Folder");
    menu.addItem(kIdResetDefault, "Reset to Default");

    menu.showMenuAsync(
        juce::PopupMenu::Options().withTargetComponent(&presetDisplayBtn_).withMinimumWidth(260),
        [this](int result) {
            auto& mgr = processor_.getPresetManager();
            if (result >= 1000) {
                const int idx = result - 1000;
                if (mgr.loadPreset(idx)) {
                    rightStatusLabel_.setText("Loaded preset: " + mgr.getCurrentPresetName(), juce::dontSendNotification);
                    refreshUiFromState();
                    resized();
                    repaint();
                }
            } else if (result == kIdSaveAs) {
                promptSaveUserPreset();
            } else if (result == kIdOverwrite) {
                juce::String msg;
                mgr.saveUserPreset(mgr.getCurrentPresetName(), msg);
                rightStatusLabel_.setText(msg, juce::dontSendNotification);
                refreshUiFromState();
            } else if (result == kIdDelete) {
                juce::String msg;
                mgr.deleteCurrentUserPreset(msg);
                rightStatusLabel_.setText(msg, juce::dontSendNotification);
                refreshUiFromState();
            } else if (result == kIdOpenFolder) {
                const auto dir = mgr.getUserPresetsDirectory();
                dir.createDirectory();
                dir.revealToUser();
            } else if (result == kIdResetDefault) {
                mgr.resetToDefault();
                rightStatusLabel_.setText("Reset to default preset", juce::dontSendNotification);
                refreshUiFromState();
            }
        });
}

void OpenPickupAudioProcessorEditor::promptSaveUserPreset() {
    auto* dialog = new juce::AlertWindow(
        "Save OpenPickup Preset",
        "Enter a name for your custom preset (saved to Documents/OpenPickup/Presets):",
        juce::MessageBoxIconType::NoIcon);
    dialog->setLookAndFeel(&lookAndFeel_);

    const auto& pm = processor_.getPresetManager();
    const juce::String defaultName = pm.isCurrentPresetUser()
                                         ? pm.getCurrentPresetName()
                                         : ("My " + pm.getCurrentPresetName());
    dialog->addTextEditor("presetName", defaultName, "Preset Name:");
    dialog->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    dialog->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

    juce::Component::SafePointer<OpenPickupAudioProcessorEditor> safeThis(this);
    juce::Component::SafePointer<juce::AlertWindow> safeDialog(dialog);

    dialog->enterModalState(true, juce::ModalCallbackFunction::create([safeThis, safeDialog](int result) {
        if (result == 1 && safeThis != nullptr && safeDialog != nullptr) {
            const juce::String chosen = safeDialog->getTextEditorContents("presetName");
            juce::String status;
            safeThis->processor_.getPresetManager().saveUserPreset(chosen, status);
            safeThis->rightStatusLabel_.setText(status, juce::dontSendNotification);
            safeThis->refreshUiFromState();
        }
    }), true);
}

void OpenPickupAudioProcessorEditor::refreshUiFromState() {
    auto& apvts = processor_.getAPVTS();
    auto loadVal = [&](const char* id, float def) noexcept {
        if (auto* p = apvts.getRawParameterValue(id)) return p->load(std::memory_order_relaxed);
        return def;
    };

    const auto srcMode = static_cast<SourceMode>(std::clamp(static_cast<int>(std::lround(loadVal(OpenPickupAudioProcessor::kParamSourceMode, 0.0f))), 0, 7));
    const auto srcPos = static_cast<SourcePosition>(std::clamp(static_cast<int>(std::lround(loadVal(OpenPickupAudioProcessor::kParamSourcePosition, 0.0f))), 0, 2));

    const std::array<SourceMode, 4> fromModes{
        SourceMode::DefaultTransparent,
        SourceMode::GenericHumbuckerBridge,
        SourceMode::GenericSingleCoil,
        SourceMode::GenericP90
    };
    for (std::size_t i = 0; i < fromButtons_.size(); ++i) {
        if (fromButtons_[i] != nullptr) {
            bool active = (srcMode == fromModes[i]);
            if (i == 0 && srcMode == SourceMode::CustomCalibrated) active = true;
            if (i == 1 && srcMode == SourceMode::GenericHumbuckerNeck) active = true;
            if (i == 2 && srcMode == SourceMode::GenericSingleCoilBright) active = true;
            fromButtons_[i]->setActive(active);
        }
    }

    SourcePosition displayPos = srcPos;
    if (srcMode == SourceMode::GenericHumbuckerNeck) displayPos = SourcePosition::Neck;
    else if (srcMode == SourceMode::GenericSingleCoilBright) displayPos = SourcePosition::Bridge;
    for (std::size_t i = 0; i < posButtons_.size(); ++i) {
        if (posButtons_[i] != nullptr) {
            posButtons_[i]->setActive(static_cast<int>(displayPos) == static_cast<int>(i));
        }
    }

    const char* posTag = (displayPos == SourcePosition::Neck) ? "Neck"
                       : (displayPos == SourcePosition::Middle ? "Mid" : "Bridge");
    juce::String fromSummary = juce::String("Default (") + posTag + ")";
    if (srcMode == SourceMode::GenericHumbuckerBridge || srcMode == SourceMode::GenericHumbuckerNeck)
        fromSummary = juce::String("HB ") + posTag;
    else if (srcMode == SourceMode::GenericSingleCoil || srcMode == SourceMode::GenericSingleCoilBright)
        fromSummary = juce::String("Single ") + posTag;
    else if (srcMode == SourceMode::GenericP90)
        fromSummary = juce::String("P90 ") + posTag;

    const auto viewParam = static_cast<TargetView>(std::clamp(static_cast<int>(std::lround(loadVal(OpenPickupAudioProcessor::kParamTargetView, 0.0f))), 0, 4));
    if (viewParam != currentView_) {
        currentView_ = viewParam;
        resized();
    }
    for (std::size_t i = 0; i < toButtons_.size(); ++i) {
        if (toButtons_[i] != nullptr) {
            toButtons_[i]->setActive(static_cast<int>(currentView_) == static_cast<int>(i));
        }
    }

    const bool mapMode = (currentView_ == TargetView::PickupMap);
    const bool customMode = (currentView_ == TargetView::CustomLab);
    const bool splitStageMode = !mapMode && !customMode;

    heroStage_.setVisible(splitStageMode);
    pickupMap_.setVisible(mapMode);
    customLab_.setVisible(customMode);

    const int activeSlot = std::clamp(static_cast<int>(std::lround(loadVal(OpenPickupAudioProcessor::kParamSlotA, 0.0f))),
                                      0, std::max(0, processor_.getEngine().getNumModels() - 1));

    int base = kSingleStart;
    int count = kSingleCount;
    if (currentView_ == TargetView::Humbucker) {
        base = kHumbuckerStart;
        count = kHumbuckerCount;
    } else if (currentView_ == TargetView::Acoustic) {
        base = kAcousticStart;
        count = kAcousticCount;
    }

    CircuitParams circ;
    circ.virtualVolume = std::clamp(loadVal(OpenPickupAudioProcessor::kParamVirtualVolume, 10.0f) * 0.1f, 0.0f, 1.0f);
    circ.virtualTone = std::clamp(loadVal(OpenPickupAudioProcessor::kParamVirtualTone, 10.0f) * 0.1f, 0.0f, 1.0f);
    circ.cablePf = loadVal(OpenPickupAudioProcessor::kParamCablePf, 450.0f);
    const int potChoice = static_cast<int>(std::lround(loadVal(OpenPickupAudioProcessor::kParamPotResistance, 0.0f)));
    if (potChoice == 1) circ.potKOhm = 250.0f;
    else if (potChoice == 2) circ.potKOhm = 500.0f;
    else if (potChoice == 3) circ.potKOhm = 1000.0f;
    else circ.potKOhm = -1.0f;

    for (std::size_t i = 0; i < modelTiles_.size(); ++i) {
        if (modelTiles_[i] == nullptr) continue;
        const bool show = splitStageMode && (static_cast<int>(i) < count);
        modelTiles_[i]->setVisible(show);
        if (show) {
            const int idx = base + static_cast<int>(i);
            if (const auto* m = processor_.getEngine().getModel(idx)) {
                modelTiles_[i]->setTileInfo(m->name, m->id);
                modelTiles_[i]->setActive(!mapMode && idx == activeSlot);
                const auto [f0, q] = PickupPhysicalDSP::computeRlcResonance(m->pickup, circ);
                modelTiles_[i]->setSubCaption(juce::String::formatted("f0 %.1f kHz", f0 * 0.001));
            }
        }
    }

    const auto& pm = processor_.getPresetManager();
    const juce::String presetTitle = pm.getCurrentPresetName() + (pm.isModified() ? " *" : "");
    juce::String subLine;

    const bool mapMorphActive = loadVal(OpenPickupAudioProcessor::kParamMapMorphEnabled, 0.0f) >= 0.5f;
    if (mapMorphActive) {
        std::array<OpenPickupEngine::MapBlendContribution, 4> top4{};
        const float mx = loadVal(OpenPickupAudioProcessor::kParamMapX, 0.36f);
        const float my = loadVal(OpenPickupAudioProcessor::kParamMapY, 0.89f);
        const int cnt = processor_.getEngine().computeMapBlendWeights(mx, my, top4);
        if (cnt == 1) {
            if (const auto* m = processor_.getEngine().getModel(top4[0].modelIndex)) {
                const auto [f0, q] = PickupPhysicalDSP::computeRlcResonance(m->pickup, circ);
                subLine = "FROM " + fromSummary + " -> " + juce::String(m->name)
                        + juce::String::formatted("  |  f0 %.2f kHz", f0 * 0.001);
                heroStage_.setPickupInfo(m->id, m->name,
                                         juce::String::formatted("f0 %.2f kHz  |  Q %.2f  |  %.2f H", f0 * 0.001, q, static_cast<double>(m->pickup.inductanceH)),
                                         juce::String(m->family).toUpperCase());
            }
        } else if (cnt >= 2) {
            const auto* m0 = processor_.getEngine().getModel(top4[0].modelIndex);
            const auto* m1 = processor_.getEngine().getModel(top4[1].modelIndex);
            if (m0 != nullptr && m1 != nullptr) {
                const int p0 = static_cast<int>(std::lround(top4[0].weight * 100.0f));
                const int p1 = static_cast<int>(std::lround(top4[1].weight * 100.0f));
                subLine = "Map: " + juce::String(m0->name) + " " + juce::String(p0) + "% + "
                        + juce::String(m1->name) + " " + juce::String(p1) + "%";
            }
        }
    } else if (const auto* m = processor_.getEngine().getModel(activeSlot)) {
        const auto [f0, q] = PickupPhysicalDSP::computeRlcResonance(m->pickup, circ);
        const juce::String specFull = juce::String::formatted("f0 %.2f kHz  |  Q %.2f  |  L %.2f H  |  R %.1f kOhm",
                                                              f0 * 0.001, q,
                                                              static_cast<double>(m->pickup.inductanceH),
                                                              static_cast<double>(m->pickup.resistanceOhm) * 0.001);
        subLine = "FROM " + fromSummary + " -> " + juce::String(m->name)
                + juce::String::formatted("  |  f0 %.2f kHz", f0 * 0.001);
        heroStage_.setPickupInfo(m->id, m->name, specFull, juce::String(m->family).toUpperCase());
    }

    presetDisplayBtn_.setDisplayText(presetTitle, subLine);
}

void OpenPickupAudioProcessorEditor::openImportDialog() {
    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Import Open Pickup Model (.opm)", juce::File(), "*.opm;*.json");
    fileChooser_->launchAsync(
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& chooser) {
            const auto file = chooser.getResult();
            if (file.existsAsFile()) {
                juce::String msg;
                processor_.importOpmFile(file, msg);
                rightStatusLabel_.setText(msg, juce::dontSendNotification);
            }
        });
}

void OpenPickupAudioProcessorEditor::openExportDialog() {
    fileChooser_ = std::make_unique<juce::FileChooser>(
        "Export Custom Pickup Model (.opm)", juce::File(), "*.opm");
    fileChooser_->launchAsync(
        juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& chooser) {
            auto file = chooser.getResult();
            if (file != juce::File()) {
                if (!file.hasFileExtension(".opm")) {
                    file = file.withFileExtension(".opm");
                }
                juce::String msg;
                processor_.exportCurrentOpmFile(file, false, msg);
                rightStatusLabel_.setText(msg, juce::dontSendNotification);
            }
        });
}

void OpenPickupAudioProcessorEditor::timerCallback() {
    const bool showAsio = processor_.hasStandaloneAudioSettings();
    if (showAsio != standaloneAudioVisible_) {
        standaloneAudioVisible_ = showAsio;
        audioAsioBtn_.setVisible(showAsio);
        hearMyselfButton_.setVisible(showAsio);
        resized();
    }

    const float rawIn = processor_.getEngine().getInputPeakLinear();
    const float rawOut = processor_.getEngine().getOutputPeakLinear();
    meterIn_ = (rawIn > meterIn_) ? rawIn : (meterIn_ * 0.85f);
    meterOut_ = (rawOut > meterOut_) ? rawOut : (meterOut_ * 0.85f);
    idleSleeping_ = processor_.getEngine().isIdleSleeping();

    refreshUiFromState();
    customLab_.setSampleRate(processor_.getSampleRate());

    const juce::String hwStatus = processor_.getAudioHardwareStatus();
    if (audioStatusLabel_.getText() != hwStatus) {
        audioStatusLabel_.setText(hwStatus, juce::dontSendNotification);
    }

    repaint(topBarBounds_.toNearestInt());
}

void OpenPickupAudioProcessorEditor::paint(juce::Graphics& g) {
    const auto full = getLocalBounds().toFloat();

    // 1. Matte Anodized Graphite Studio Chassis
    juce::ColourGradient bg(juce::Colour(ModernAnalogPalette::chassisMid), 0.0f, 0.0f,
                            juce::Colour(ModernAnalogPalette::bgVoid), 0.0f, full.getBottom(), false);
    g.setGradientFill(bg);
    g.fillRect(full);

    g.setColour(juce::Colour(ModernAnalogPalette::borderSubtle));
    g.drawRect(full.reduced(0.5f), 1.0f);

    // 2. Band 1 — Top Header Bar with Official OpenPickup Logo Emblem
    ModernAnalogDraw::drawAnodizedPanel(g, topBarBounds_, 7.0f, false);

    if (headerLogoMark_.isValid() && !logoMarkBounds_.isEmpty()) {
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.drawImageWithin(headerLogoMark_,
                          static_cast<int>(logoMarkBounds_.getX()),
                          static_cast<int>(logoMarkBounds_.getY()),
                          static_cast<int>(logoMarkBounds_.getWidth()),
                          static_cast<int>(logoMarkBounds_.getHeight()),
                          juce::RectanglePlacement::centred,
                          false);
    }

    const float brandX = logoMarkBounds_.getRight() + 7.0f;
    g.setFont(juce::FontOptions(16.5f, juce::Font::bold));
    g.setColour(juce::Colour(ModernAnalogPalette::textPrimary));
    g.drawText("Open", static_cast<int>(brandX), static_cast<int>(topBarBounds_.getY()) + 5, 48, 22, juce::Justification::centredLeft);
    g.setColour(juce::Colour(0xff22d3ee)); // Matches the official OpenPickup logo cyan glow
    g.drawText("Pickup", static_cast<int>(brandX) + 42, static_cast<int>(topBarBounds_.getY()) + 5, 68, 22, juce::Justification::centredLeft);

    g.setFont(juce::FontOptions(7.9f, juce::Font::bold));
    g.setColour(idleSleeping_ ? juce::Colour(ModernAnalogPalette::textMuted)
                              : juce::Colour(ModernAnalogPalette::accentBright).withAlpha(0.82f));
    g.drawText(idleSleeping_ ? "IDLE SLEEP  |  0.0 MS" : "HYBRID DSP+GRU  |  0.0 MS",
               static_cast<int>(brandX), static_cast<int>(topBarBounds_.getY()) + 26, 128, 13, juce::Justification::centredLeft);

    // Compact IN / OUT Studio LED Meters
    auto drawLedBar = [&](const char* tag, float y, float lin) {
        g.setFont(juce::FontOptions(8.4f, juce::Font::bold));
        g.setColour(juce::Colour(ModernAnalogPalette::textMuted));
        g.drawText(tag, static_cast<int>(meterBounds_.getX()), static_cast<int>(y) - 1, 22, 11, juce::Justification::centredRight);
        const juce::Rectangle<float> track(meterBounds_.getX() + 26.0f, y + 1.0f, meterBounds_.getWidth() - 28.0f, 6.2f);
        g.setColour(juce::Colour(ModernAnalogPalette::bgVoid));
        g.fillRoundedRectangle(track, 3.0f);
        const float db = 20.0f * std::log10(std::max(lin, 1e-5f));
        const float norm = std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);
        const auto col = (norm > 0.90f)
                             ? juce::Colour(ModernAnalogPalette::dangerRed)
                             : (norm > 0.72f ? juce::Colour(ModernAnalogPalette::warmAmber)
                                             : juce::Colour(ModernAnalogPalette::accentBright));
        if (norm > 0.01f) {
            g.setColour(col);
            g.fillRoundedRectangle(track.withWidth(track.getWidth() * norm), 3.0f);
        }
    };
    drawLedBar("IN", meterBounds_.getY() + 3.0f, meterIn_);
    drawLedBar("OUT", meterBounds_.getY() + 16.5f, meterOut_);

    // 3. Band 2 — Full-Width Horizontal FROM (4 Types + Pos) -> TO Signal Routing Bar
    ModernAnalogDraw::drawAnodizedPanel(g, routingBarBounds_, 7.0f, true);
    if (!posSwitchFrameBounds_.isEmpty()) {
        g.setColour(juce::Colour(ModernAnalogPalette::bgVoid).withAlpha(0.82f));
        g.fillRoundedRectangle(posSwitchFrameBounds_, 6.0f);
        g.setColour(juce::Colour(ModernAnalogPalette::warmAmber).withAlpha(0.32f));
        g.drawRoundedRectangle(posSwitchFrameBounds_, 6.0f, 0.9f);
    }
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.setColour(juce::Colour(ModernAnalogPalette::accentBright));
    g.drawText("FROM", static_cast<int>(routingFromTagX_), static_cast<int>(routingBarBounds_.getY()),
               36, static_cast<int>(routingBarBounds_.getHeight()), juce::Justification::centred);
    g.drawText("TO", static_cast<int>(routingToTagX_), static_cast<int>(routingBarBounds_.getY()),
               22, static_cast<int>(routingBarBounds_.getHeight()), juce::Justification::centred);

    const float ay = routingBarBounds_.getCentreY();
    g.setColour(juce::Colour(ModernAnalogPalette::accentMid));
    g.drawLine(routingArrowX_ - 8.0f, ay, routingArrowX_ + 5.0f, ay, 1.8f);
    juce::Path arrowHead;
    arrowHead.startNewSubPath(routingArrowX_ + 1.0f, ay - 4.2f);
    arrowHead.lineTo(routingArrowX_ + 6.5f, ay);
    arrowHead.lineTo(routingArrowX_ + 1.0f, ay + 4.2f);
    g.strokePath(arrowHead, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 4. Band 3 — Right Pickup Selector Panel Frame (in Split Stage Mode)
    const bool splitStageMode = (currentView_ != TargetView::PickupMap && currentView_ != TargetView::CustomLab);
    if (splitStageMode && !modelGridBounds_.isEmpty()) {
        ModernAnalogDraw::drawAnodizedPanel(g, modelGridBounds_, 8.0f, true);
        juce::String gridTitle = "SINGLE-COIL & P90 ARCHETYPES";
        if (currentView_ == TargetView::Humbucker) gridTitle = "HUMBUCKER ARCHETYPES";
        else if (currentView_ == TargetView::Acoustic) gridTitle = "ACOUSTIC & PIEZO ARCHETYPES";

        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.setColour(juce::Colour(ModernAnalogPalette::textSecondary));
        g.drawText(gridTitle, modelGridBounds_.reduced(14.0f, 7.0f).removeFromTop(14.0f), juce::Justification::centredLeft);
    }

    // 5. Band 4 — Full-Width Single-Piece Brushed Titanium Bottom Console Deck
    if (!consoleDeckBounds_.isEmpty()) {
        ModernAnalogDraw::drawBrushedConsoleDeck(g, consoleDeckBounds_, 8.0f);

        const float topY = consoleDeckBounds_.getY() + 6.0f;
        const float botY = consoleDeckBounds_.getBottom() - 8.0f;
        g.setColour(juce::Colour(ModernAnalogPalette::borderBright).withAlpha(0.55f));
        g.drawVerticalLine(static_cast<int>(consoleDividerX_), topY + 2.0f, botY);

        g.setFont(juce::FontOptions(9.2f, juce::Font::bold));
        g.setColour(juce::Colour(ModernAnalogPalette::accentBright).withAlpha(0.88f));
        g.drawText("GUITAR ELECTRONICS",
                   juce::Rectangle<float>(consoleDeckBounds_.getX() + 24.0f, topY,
                                          consoleDividerX_ - consoleDeckBounds_.getX() - 32.0f, 13.0f),
                   juce::Justification::centredLeft);

        g.setColour(juce::Colour(ModernAnalogPalette::platinumIce).withAlpha(0.85f));
        g.drawText("TONE SHAPING & OUTPUT STAGE",
                   juce::Rectangle<float>(consoleDividerX_ + 16.0f, topY,
                                          consoleDeckBounds_.getRight() - consoleDividerX_ - 34.0f, 13.0f),
                   juce::Justification::centredLeft);
    }

    // 6. Band 5 — Bottom Hardware Status Bar
    g.setColour(juce::Colour(ModernAnalogPalette::bgVoid));
    g.fillRoundedRectangle(statusBarBounds_, 4.0f);
    g.setColour(juce::Colour(ModernAnalogPalette::borderSubtle));
    g.drawRoundedRectangle(statusBarBounds_, 4.0f, 0.8f);
}

void OpenPickupAudioProcessorEditor::resized() {
    auto area = getLocalBounds().reduced(12, 10);

    // --- Band 1: Top Header Bar (48 px) ---
    auto topBar = area.removeFromTop(48);
    topBarBounds_ = topBar.toFloat();
    area.removeFromTop(7);

    auto topInner = topBar.reduced(8, 6);
    powerButton_.setBounds(topInner.removeFromLeft(34).withSizeKeepingCentre(30, 30));
    topInner.removeFromLeft(6);
    logoMarkBounds_ = topInner.removeFromLeft(52).toFloat();
    topInner.removeFromLeft(126); // OpenPickup wordmark + subtitle space

    if (standaloneAudioVisible_) {
        audioAsioBtn_.setBounds(topInner.removeFromRight(94).reduced(0, 2));
        topInner.removeFromRight(6);
        hearMyselfButton_.setBounds(topInner.removeFromRight(92).reduced(0, 2));
        topInner.removeFromRight(8);
    }
    meterBounds_ = topInner.removeFromRight(88).reduced(0, 2).toFloat();
    topInner.removeFromRight(10);

    // Center Interactive Studio Preset Bar: [<] [Preset OLED Dropdown] [>] [Save]
    savePresetBtn_.setBounds(topInner.removeFromRight(46).reduced(0, 2));
    topInner.removeFromRight(5);
    oledDisplayBounds_ = topInner.toFloat();
    prevPresetBtn_.setBounds(topInner.removeFromLeft(25).reduced(1, 2));
    nextPresetBtn_.setBounds(topInner.removeFromRight(25).reduced(1, 2));
    presetDisplayBtn_.setBounds(topInner.reduced(3, 0));

    // --- Band 2: Full-Width Horizontal FROM (4 Types + Neck/Mid/Bridge) -> TO Routing Strip (46 px) ---
    auto routeBar = area.removeFromTop(46);
    routingBarBounds_ = routeBar.toFloat();
    area.removeFromTop(8);

    {
        auto inner = routeBar.reduced(6, 5);
        const int fromSectionW = static_cast<int>(inner.getWidth() * 0.525f);
        auto fromArea = inner.removeFromLeft(fromSectionW);
        auto arrowArea = inner.removeFromLeft(22);
        auto toArea = inner;

        routingFromTagX_ = static_cast<float>(fromArea.getX());
        fromArea.removeFromLeft(36);

        const int posW = std::clamp(static_cast<int>(fromArea.getWidth() * 0.305f), 130, 162);
        auto posArea = fromArea.removeFromRight(posW);
        posSwitchFrameBounds_ = posArea.toFloat();
        fromArea.removeFromRight(6);

        // 4 spacious FROM pickup type pills
        constexpr std::array<float, 4> kFromWeights{ 0.24f, 0.30f, 0.24f, 0.22f };
        const int totalFromW = fromArea.getWidth();
        for (std::size_t i = 0; i < fromButtons_.size(); ++i) {
            const int w = (i + 1 == fromButtons_.size())
                              ? fromArea.getWidth()
                              : static_cast<int>(std::lround(totalFromW * kFromWeights[i]));
            if (fromButtons_[i] != nullptr) {
                fromButtons_[i]->setBounds(fromArea.removeFromLeft(w).reduced(2, 0));
            }
        }

        // 3-way segmented Position switch (NECK | MID | BRIDGE)
        auto posInner = posArea.reduced(2, 1);
        constexpr std::array<float, 3> kPosWeights{ 0.34f, 0.27f, 0.39f };
        const int totalPosW = posInner.getWidth();
        for (std::size_t i = 0; i < posButtons_.size(); ++i) {
            const int w = (i + 1 == posButtons_.size())
                              ? posInner.getWidth()
                              : static_cast<int>(std::lround(totalPosW * kPosWeights[i]));
            if (posButtons_[i] != nullptr) {
                posButtons_[i]->setBounds(posInner.removeFromLeft(w));
            }
        }

        routingArrowX_ = static_cast<float>(arrowArea.getCentreX());

        routingToTagX_ = static_cast<float>(toArea.getX());
        toArea.removeFromLeft(24);
        const int toW = toArea.getWidth() / static_cast<int>(toButtons_.size());
        for (std::size_t i = 0; i < toButtons_.size(); ++i) {
            if (toButtons_[i] != nullptr) {
                toButtons_[i]->setBounds(toArea.removeFromLeft(toW).reduced(2, 0));
            }
        }
    }

    // --- Band 5: Bottom Hardware Status Bar (24 px) ---
    auto statusRow = area.removeFromBottom(24);
    statusBarBounds_ = statusRow.toFloat();
    auto statusInner = statusRow.reduced(10, 2);
    audioStatusLabel_.setBounds(statusInner.removeFromLeft(static_cast<int>(statusInner.getWidth() * 0.56f)));
    rightStatusLabel_.setBounds(statusInner);
    area.removeFromBottom(7);

    // --- Band 4: Full-Width Single-Piece Brushed Titanium Bottom Console Deck (136 px) ---
    auto deckBox = area.removeFromBottom(136);
    consoleDeckBounds_ = deckBox.toFloat();
    area.removeFromBottom(8);

    {
        auto inner = deckBox.reduced(18, 6);
        inner.removeFromTop(16);

        auto leftBay = inner.removeFromLeft(static_cast<int>(inner.getWidth() * 0.48f));
        consoleDividerX_ = static_cast<float>(leftBay.getRight() + 6);
        inner.removeFromLeft(14);
        auto rightBay = inner;

        auto placeKnob = [](LabeledKnob& k, juce::Rectangle<int> c) {
            k.label.setBounds(c.removeFromTop(14));
            k.slider.setBounds(c.reduced(4, 0));
        };

        const int lw = leftBay.getWidth() / 3;
        placeKnob(volumeKnob_, leftBay.removeFromLeft(lw));
        placeKnob(toneKnob_, leftBay.removeFromLeft(lw));
        {
            auto potCell = leftBay.reduced(8, 0);
            potDeckLabel_.setBounds(potCell.removeFromTop(14));
            potDeckBox_.setBounds(potCell.withSizeKeepingCentre(std::min(126, potCell.getWidth()), 30));
        }

        const int rw = rightBay.getWidth() / 3;
        placeKnob(brightnessKnob_, rightBay.removeFromLeft(rw));
        placeKnob(neuralMixKnob_, rightBay.removeFromLeft(rw));
        placeKnob(outputGainKnob_, rightBay);
    }

    // --- Band 3: Main Middle Stage ---
    const bool wideOverlayView = (currentView_ == TargetView::PickupMap || currentView_ == TargetView::CustomLab);
    if (wideOverlayView) {
        pickupMap_.setBounds(area);
        customLab_.setBounds(area);
        modelGridBounds_ = {};
    } else {
        auto leftHero = area.removeFromLeft(static_cast<int>(area.getWidth() * 0.445f));
        area.removeFromLeft(8);
        auto rightGrid = area;

        heroStage_.setBounds(leftHero);
        modelGridBounds_ = rightGrid.toFloat();

        auto gridInner = rightGrid.reduced(10, 8);
        gridInner.removeFromTop(20);

        if (currentView_ == TargetView::Acoustic) {
            const int cardH = std::min(176, gridInner.getHeight() - 36);
            auto row = gridInner.withSizeKeepingCentre(gridInner.getWidth(), cardH);
            const int cw = row.getWidth() / 3;
            for (int i = 0; i < kAcousticCount; ++i) {
                if (modelTiles_[static_cast<std::size_t>(i)] != nullptr) {
                    modelTiles_[static_cast<std::size_t>(i)]->setBounds(row.removeFromLeft(cw).reduced(5));
                }
            }
        } else {
            const int rowH = gridInner.getHeight() / 3;
            for (int r = 0; r < 3; ++r) {
                auto row = gridInner.removeFromTop(rowH);
                const int cw = row.getWidth() / 3;
                for (int c = 0; c < 3; ++c) {
                    const int idx = r * 3 + c;
                    if (modelTiles_[static_cast<std::size_t>(idx)] != nullptr) {
                        modelTiles_[static_cast<std::size_t>(idx)]->setBounds(row.removeFromLeft(cw).reduced(4));
                    }
                }
            }
        }
    }
}

} // namespace openpickup

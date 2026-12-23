#include "plugin/PresetManager.h"
#include "plugin/PluginProcessor.h"

#include <algorithm>

namespace openpickup {

namespace {

juce::String computeParamSignature(const juce::AudioProcessorValueTreeState& apvts) {
    static constexpr const char* kTrackedIds[] = {
        OpenPickupAudioProcessor::kParamSourceMode,
        OpenPickupAudioProcessor::kParamSourcePosition,
        OpenPickupAudioProcessor::kParamSourceMatch,
        OpenPickupAudioProcessor::kParamSlotA,
        OpenPickupAudioProcessor::kParamSlotB,
        OpenPickupAudioProcessor::kParamMorphX,
        OpenPickupAudioProcessor::kParamMorphY,
        OpenPickupAudioProcessor::kParamMapMorphEnabled,
        OpenPickupAudioProcessor::kParamMapX,
        OpenPickupAudioProcessor::kParamMapY,
        OpenPickupAudioProcessor::kParamCustomLowDb,
        OpenPickupAudioProcessor::kParamCustomMidDb,
        OpenPickupAudioProcessor::kParamCustomResShift,
        OpenPickupAudioProcessor::kParamNeuralMix,
        OpenPickupAudioProcessor::kParamBodyResonance,
        OpenPickupAudioProcessor::kParamVirtualVolume,
        OpenPickupAudioProcessor::kParamVirtualTone,
        OpenPickupAudioProcessor::kParamPotResistance,
        OpenPickupAudioProcessor::kParamCablePf,
        OpenPickupAudioProcessor::kParamInputTrimDb,
        OpenPickupAudioProcessor::kParamNoiseGateDb,
        OpenPickupAudioProcessor::kParamOutputGainDb
    };
    juce::String sig;
    for (const char* id : kTrackedIds) {
        if (const auto* p = apvts.getRawParameterValue(id)) {
            sig += juce::String::formatted("%.3f|", static_cast<double>(p->load(std::memory_order_relaxed)));
        }
    }
    return sig;
}

void setParamReal(juce::AudioProcessorValueTreeState& apvts, const char* id, float realVal) {
    if (auto* p = apvts.getParameter(id)) {
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->convertTo0to1(realVal));
        p->endChangeGesture();
    }
}

} // namespace

PresetManager::PresetManager(juce::AudioProcessorValueTreeState& apvts)
    : apvts_(apvts) {
    buildFactoryPresets();
    refreshUserPresets();
    captureBaselineSnapshot();
}

void PresetManager::buildFactoryPresets() {
    factoryPresets_.clear();

    // --- 1. Humbucker Neck -> Classic Single-Coil & T-Style ---
    factoryPresets_.push_back({
        "HB Neck -> Single-Coil", "HB Neck -> '62 S-Neck Glass",
        1, 0, 100.0f, 0, 0, 0.0f, 100.0f, 0.0f, 10.0f, 10.0f, 1, 450.0f, 0.0f, 0.0f, 0.0f, 0.0f
    });
    factoryPresets_.push_back({
        "HB Neck -> Single-Coil", "HB Neck -> '54 S-Neck Bell",
        1, 0, 100.0f, 0, 1, 6.0f, 100.0f, 0.0f, 10.0f, 10.0f, 1, 420.0f, 0.0f, 0.0f, 0.0f, 0.0f
    });
    factoryPresets_.push_back({
        "HB Neck -> Single-Coil", "HB Neck -> S-Pos 4 Quack",
        1, 0, 100.0f, 0, 4, 4.0f, 100.0f, 0.0f, 10.0f, 10.0f, 1, 450.0f, 0.0f, 0.0f, 0.0f, 0.5f
    });
    factoryPresets_.push_back({
        "HB Neck -> Single-Coil", "HB Neck -> '52 T-Bridge Twang",
        1, 0, 100.0f, 0, 6, 8.0f, 100.0f, 0.0f, 10.0f, 10.0f, 1, 400.0f, -0.5f, 0.8f, 0.0f, 0.0f
    });
    factoryPresets_.push_back({
        "HB Neck -> Single-Coil", "HB Neck -> T-Neck Chrome",
        1, 0, 100.0f, 0, 7, 0.0f, 100.0f, 0.0f, 10.0f, 9.5f, 1, 450.0f, 0.5f, 0.0f, 0.0f, 0.0f
    });

    // --- 2. Humbucker Bridge -> Single-Coil & P90 ---
    factoryPresets_.push_back({
        "HB Bridge -> Single-Coil", "HB Bridge -> '62 S-Neck Glass",
        1, 2, 100.0f, 0, 0, -4.0f, 100.0f, 0.0f, 10.0f, 10.0f, 1, 460.0f, 0.8f, -0.6f, 0.0f, 0.0f
    });
    factoryPresets_.push_back({
        "HB Bridge -> Single-Coil", "HB Bridge -> S-Bridge Bite",
        1, 2, 100.0f, 0, 2, 0.0f, 100.0f, 0.0f, 10.0f, 10.0f, 1, 450.0f, 0.0f, 0.0f, 0.0f, 0.0f
    });
    factoryPresets_.push_back({
        "HB Bridge -> Single-Coil", "HB Bridge -> S-Pos 2 Funk",
        1, 2, 100.0f, 0, 5, 6.0f, 100.0f, 0.0f, 10.0f, 10.0f, 1, 430.0f, 0.0f, 0.0f, 0.0f, 0.5f
    });
    factoryPresets_.push_back({
        "HB Bridge -> Single-Coil", "HB Bridge -> '52 T-Bridge Twang",
        1, 2, 100.0f, 0, 6, 4.0f, 100.0f, 0.0f, 10.0f, 10.0f, 1, 400.0f, 0.0f, 0.6f, 0.0f, 0.0f
    });
    factoryPresets_.push_back({
        "HB Bridge -> Single-Coil", "HB Bridge -> P90 Raw Growl",
        1, 2, 100.0f, 0, 8, 0.0f, 100.0f, 0.0f, 10.0f, 10.0f, 2, 450.0f, 0.5f, 1.0f, 0.0f, 0.0f
    });

    // --- 3. Single-Coil -> Humbucker ---
    factoryPresets_.push_back({
        "Single -> Humbucker", "Single Neck -> '59 PAF Neck",
        3, 0, 100.0f, 1, 10, -4.0f, 100.0f, 0.0f, 10.0f, 9.2f, 2, 480.0f, 0.8f, 0.6f, 0.0f, 0.5f
    });
    factoryPresets_.push_back({
        "Single -> Humbucker", "Single Bridge -> '59 PAF Bridge",
        3, 2, 100.0f, 1, 9, 0.0f, 100.0f, 0.0f, 10.0f, 10.0f, 2, 450.0f, 0.4f, 0.5f, 0.0f, 0.5f
    });
    factoryPresets_.push_back({
        "Single -> Humbucker", "Single Bridge -> Modern High-Out",
        3, 2, 100.0f, 1, 12, 4.0f, 100.0f, 0.0f, 10.0f, 10.0f, 2, 420.0f, 0.0f, 1.2f, 0.0f, 1.0f
    });
    factoryPresets_.push_back({
        "Single -> Humbucker", "Single Bridge -> Active Ceramic",
        3, 2, 100.0f, 1, 13, 6.0f, 100.0f, 0.0f, 10.0f, 10.0f, 3, 250.0f, -0.5f, 1.0f, 0.0f, 1.5f
    });

    // --- 4. Acoustic & Piezo ---
    factoryPresets_.push_back({
        "Acoustic & Piezo", "Electric -> Dreadnought Acoustic",
        0, 0, 100.0f, 2, 18, 0.0f, 0.0f, 85.0f, 10.0f, 10.0f, 3, 250.0f, 0.0f, 0.0f, 0.0f, 0.0f
    });
    factoryPresets_.push_back({
        "Acoustic & Piezo", "Electric -> Studio Mic Acoustic",
        0, 0, 100.0f, 2, 19, 0.0f, 0.0f, 78.0f, 10.0f, 10.0f, 3, 250.0f, 0.0f, 0.0f, 0.0f, 0.0f
    });
    factoryPresets_.push_back({
        "Acoustic & Piezo", "Electric -> Piezo Sparkle",
        0, 2, 100.0f, 2, 20, 8.0f, 0.0f, 70.0f, 10.0f, 10.0f, 3, 200.0f, 0.0f, 0.0f, 0.0f, 0.0f
    });
}

juce::File PresetManager::getUserPresetsDirectory() const {
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
        .getChildFile("OpenPickup")
        .getChildFile("Presets");
}

void PresetManager::refreshUserPresets() {
    rebuildEntries();
}

void PresetManager::rebuildEntries() {
    const juce::String prevName = currentName_;
    entries_.clear();

    for (std::size_t i = 0; i < factoryPresets_.size(); ++i) {
        PresetEntry e;
        e.category = factoryPresets_[i].category;
        e.name = factoryPresets_[i].name;
        e.isUser = false;
        e.factoryIndex = static_cast<int>(i);
        entries_.push_back(std::move(e));
    }

    const auto userDir = getUserPresetsDirectory();
    if (userDir.isDirectory()) {
        auto files = userDir.findChildFiles(juce::File::findFiles, false, "*.oppreset");
        files.sort();
        for (const auto& f : files) {
            PresetEntry e;
            e.category = "User Presets";
            e.name = f.getFileNameWithoutExtension();
            e.isUser = true;
            e.file = f;
            entries_.push_back(std::move(e));
        }
    }

    currentIndex_ = 0;
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].name == prevName) {
            currentIndex_ = static_cast<int>(i);
            break;
        }
    }
}

const PresetManager::PresetEntry* PresetManager::getPreset(int index) const noexcept {
    if (index < 0 || index >= static_cast<int>(entries_.size())) {
        return nullptr;
    }
    return &entries_[static_cast<std::size_t>(index)];
}

juce::String PresetManager::getCurrentPresetName() const {
    if (currentName_.isNotEmpty()) {
        return currentName_;
    }
    if (const auto* e = getPreset(currentIndex_)) {
        return e->name;
    }
    return "Default";
}

bool PresetManager::isCurrentPresetUser() const noexcept {
    if (const auto* e = getPreset(currentIndex_)) {
        return e->isUser;
    }
    return false;
}

bool PresetManager::isModified() const {
    if (baselineSignature_.isEmpty()) {
        return false;
    }
    return computeParamSignature(apvts_) != baselineSignature_;
}

void PresetManager::captureBaselineSnapshot() {
    baselineSignature_ = computeParamSignature(apvts_);
}

void PresetManager::applyFactorySpec(const FactoryPreset& fp) {
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamBypass, 0.0f);
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamSourceMode, static_cast<float>(fp.sourceMode));
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamSourcePosition, static_cast<float>(fp.sourcePosition));
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamSourceMatch, fp.sourceMatch);
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamTargetView, static_cast<float>(fp.targetView));
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamMapMorphEnabled, 0.0f);
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamMorphX, 0.0f);
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamSlotA, static_cast<float>(fp.slotA));
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamMorphY, fp.brightness);
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamNeuralMix, fp.neuralMix);
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamBodyResonance, fp.bodyMix);
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamVirtualVolume, fp.virtualVolume);
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamVirtualTone, fp.virtualTone);
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamPotResistance, static_cast<float>(fp.potResistance));
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamCablePf, fp.cablePf);
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamCustomLowDb, fp.customLowDb);
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamCustomMidDb, fp.customMidDb);
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamCustomResShift, fp.customResShift);
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamInputTrimDb, 0.0f);
    setParamReal(apvts_, OpenPickupAudioProcessor::kParamOutputGainDb, fp.outputGainDb);
}

bool PresetManager::loadFactoryPreset(int factoryIdx) {
    if (factoryIdx < 0 || factoryIdx >= static_cast<int>(factoryPresets_.size())) {
        return false;
    }
    return loadPreset(factoryIdx);
}

bool PresetManager::loadPreset(int index) {
    const auto* e = getPreset(index);
    if (e == nullptr) {
        return false;
    }

    if (!e->isUser) {
        if (e->factoryIndex < 0 || e->factoryIndex >= static_cast<int>(factoryPresets_.size())) {
            return false;
        }
        applyFactorySpec(factoryPresets_[static_cast<std::size_t>(e->factoryIndex)]);
        currentIndex_ = index;
        currentName_ = e->name;
        captureBaselineSnapshot();
        return true;
    }

    // Load User XML `.oppreset` cleanly
    if (!e->file.existsAsFile()) {
        refreshUserPresets();
        return false;
    }
    if (auto xml = juce::XmlDocument::parse(e->file)) {
        if (xml->hasTagName(apvts_.state.getType())) {
            apvts_.replaceState(juce::ValueTree::fromXml(*xml));
            currentIndex_ = index;
            currentName_ = e->name;
            captureBaselineSnapshot();
            return true;
        }
    }
    return false;
}

void PresetManager::stepPreset(int delta) {
    const int n = getNumPresets();
    if (n <= 0) return;
    const int next = (currentIndex_ + delta + n) % n;
    loadPreset(next);
}

void PresetManager::resetToDefault() {
    loadFactoryPreset(0);
}

bool PresetManager::saveUserPreset(const juce::String& rawName, juce::String& statusOut) {
    const juce::String cleanName = juce::File::createLegalFileName(rawName.trim());
    if (cleanName.isEmpty()) {
        statusOut = "Preset name cannot be empty.";
        return false;
    }

    const auto dir = getUserPresetsDirectory();
    if (!dir.createDirectory()) {
        statusOut = "Could not create presets folder: " + dir.getFullPathName();
        return false;
    }

    const auto targetFile = dir.getChildFile(cleanName + ".oppreset");
    auto state = apvts_.copyState();
    if (auto xml = state.createXml()) {
        xml->setAttribute("presetName", cleanName);
        if (!xml->writeTo(targetFile)) {
            statusOut = "Failed to save preset file: " + targetFile.getFullPathName();
            return false;
        }
    } else {
        statusOut = "Could not serialize preset state.";
        return false;
    }

    currentName_ = cleanName;
    refreshUserPresets();
    captureBaselineSnapshot();
    statusOut = "Saved preset: " + cleanName;
    return true;
}

bool PresetManager::deleteCurrentUserPreset(juce::String& statusOut) {
    const auto* e = getPreset(currentIndex_);
    if (e == nullptr || !e->isUser) {
        statusOut = "Factory presets cannot be deleted.";
        return false;
    }
    const juce::String deletedName = e->name;
    const bool ok = e->file.deleteFile();
    refreshUserPresets();
    if (ok) {
        loadPreset(std::clamp(currentIndex_ - 1, 0, std::max(0, getNumPresets() - 1)));
        statusOut = "Deleted user preset: " + deletedName;
        return true;
    }
    statusOut = "Could not delete preset file.";
    return false;
}

void PresetManager::setCurrentPresetNameFromState(const juce::String& name) {
    if (name.isEmpty()) {
        return;
    }
    currentName_ = name;
    for (std::size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].name == name) {
            currentIndex_ = static_cast<int>(i);
            break;
        }
    }
    captureBaselineSnapshot();
}

} // namespace openpickup

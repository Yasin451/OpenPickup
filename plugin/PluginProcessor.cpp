#include "plugin/PluginProcessor.h"
#include "plugin/PluginEditor.h"

#include "OpenPickupModelsBinaryData.h"

#include <algorithm>
#include <cmath>

namespace openpickup {

namespace {

struct BuiltInModelEntry {
    const char* data;
    int size;
};

juce::StringArray buildDefaultModelNameList() {
    return juce::StringArray{
        // 0..8 Single-Coil & P90 (Flagship S-Style & T-Style Lineup)
        "'62 S-Neck Glass",
        "'54 S-Neck Bell",
        "S-Bridge Bite",
        "S-Middle Woody",
        "S-Pos 4 (N+M)",
        "S-Pos 2 (B+M)",
        "'52 T-Bridge Twang",
        "T-Neck Chrome",
        "P90 Soapbar",
        // 9..17 Humbucker (9 Position-Aware Models)
        "'59 PAF Bridge",
        "'59 PAF Neck",
        "Classic Rock HB",
        "Modern High-Out",
        "Active Ceramic",
        "Dual Rails HB",
        "Bright Filter HB",
        "Wide Range Neck",
        "Coil-Split Hybrid",
        // 18..20 Acoustic & Piezo (3)
        "Dreadnought",
        "Studio Acoustic",
        "Piezo Sparkle"
    };
}

} // namespace

OpenPickupAudioProcessor::OpenPickupAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      modelDisplayNames_(buildDefaultModelNameList()),
      apvts_(*this, nullptr, "OPENPICKUP_STATE", createParameterLayout(modelDisplayNames_)),
      presetManager_(apvts_) {
    loadBuiltInModels();

    pBypass_ = apvts_.getRawParameterValue(kParamBypass);
    pMute_ = apvts_.getRawParameterValue(kParamMute);
    pSourceMode_ = apvts_.getRawParameterValue(kParamSourceMode);
    pSourcePosition_ = apvts_.getRawParameterValue(kParamSourcePosition);
    pSourceMatch_ = apvts_.getRawParameterValue(kParamSourceMatch);
    pSlotA_ = apvts_.getRawParameterValue(kParamSlotA);
    pSlotB_ = apvts_.getRawParameterValue(kParamSlotB);
    pMorphX_ = apvts_.getRawParameterValue(kParamMorphX);
    pMorphY_ = apvts_.getRawParameterValue(kParamMorphY);
    pMapMorphEnabled_ = apvts_.getRawParameterValue(kParamMapMorphEnabled);
    pMapX_ = apvts_.getRawParameterValue(kParamMapX);
    pMapY_ = apvts_.getRawParameterValue(kParamMapY);
    pCustomLowDb_ = apvts_.getRawParameterValue(kParamCustomLowDb);
    pCustomMidDb_ = apvts_.getRawParameterValue(kParamCustomMidDb);
    pCustomResShift_ = apvts_.getRawParameterValue(kParamCustomResShift);
    pNeuralMix_ = apvts_.getRawParameterValue(kParamNeuralMix);
    pBodyResonance_ = apvts_.getRawParameterValue(kParamBodyResonance);
    pVirtualVolume_ = apvts_.getRawParameterValue(kParamVirtualVolume);
    pVirtualTone_ = apvts_.getRawParameterValue(kParamVirtualTone);
    pPotResistance_ = apvts_.getRawParameterValue(kParamPotResistance);
    pCablePf_ = apvts_.getRawParameterValue(kParamCablePf);
    pInputTrimDb_ = apvts_.getRawParameterValue(kParamInputTrimDb);
    pNoiseGateDb_ = apvts_.getRawParameterValue(kParamNoiseGateDb);
    pOutputGainDb_ = apvts_.getRawParameterValue(kParamOutputGainDb);

    engine_.prepare(48000.0, 512);
    const auto initParams = readCurrentParameters();
    engine_.syncNeuralWeightsForSelection(initParams.slotAIndex, initParams.slotBIndex, initParams.morphX);
    lastDominantSlot_.store(initParams.slotAIndex, std::memory_order_relaxed);
    engine_.updateParameters(initParams, true);
}

OpenPickupAudioProcessor::~OpenPickupAudioProcessor() {
    cancelPendingUpdate();
}

int OpenPickupAudioProcessor::getNumPrograms() {
    return std::max(1, presetManager_.getNumFactoryPresets());
}

int OpenPickupAudioProcessor::getCurrentProgram() {
    const int idx = presetManager_.getCurrentPresetIndex();
    return std::clamp(idx, 0, getNumPrograms() - 1);
}

void OpenPickupAudioProcessor::setCurrentProgram(int index) {
    presetManager_.loadFactoryPreset(index);
}

const juce::String OpenPickupAudioProcessor::getProgramName(int index) {
    if (const auto* e = presetManager_.getPreset(index)) {
        return e->name;
    }
    return "Default";
}

void OpenPickupAudioProcessor::loadBuiltInModels() {
    using namespace openpickup_models;
    const BuiltInModelEntry entries[] = {
        // 0..8 Single-Coil & P90 (Row 1: S-Neck/S-Bridge, Row 2: S-Mid/Pos4/Pos2, Row 3: T-Style/P90)
        { single_vintage_60s_opm, single_vintage_60s_opmSize },
        { single_modern_opm, single_modern_opmSize },
        { single_active_opm, single_active_opmSize },
        { single_hot_opm, single_hot_opmSize },
        { single_neck_mid_opm, single_neck_mid_opmSize },
        { single_bridge_mid_opm, single_bridge_mid_opmSize },
        { single_twang_bridge_opm, single_twang_bridge_opmSize },
        { single_twang_neck_opm, single_twang_neck_opmSize },
        { p90_vintage_opm, p90_vintage_opmSize },
        // 9..17 Humbucker (Row 1: PAF Bridge, PAF Neck, Classic Rock ...)
        { hb_vintage_paf_opm, hb_vintage_paf_opmSize },
        { hb_jazz_warm_opm, hb_jazz_warm_opmSize },
        { hb_classic_rock_opm, hb_classic_rock_opmSize },
        { hb_modern_high_opm, hb_modern_high_opmSize },
        { hb_active_ceramic_opm, hb_active_ceramic_opmSize },
        { hb_dual_rails_opm, hb_dual_rails_opmSize },
        { hb_bright_filter_opm, hb_bright_filter_opmSize },
        { hb_wide_range_opm, hb_wide_range_opmSize },
        { hb_split_coil_opm, hb_split_coil_opmSize },
        // 18..20 Acoustic & Piezo
        { acoustic_dreadnought_opm, acoustic_dreadnought_opmSize },
        { acoustic_studio_mic_opm, acoustic_studio_mic_opmSize },
        { acoustic_piezo_opm, acoustic_piezo_opmSize }
    };

    engine_.clearModels();
    juce::StringArray loadedNames;
    for (const auto& entry : entries) {
        OpenPickupModel model;
        std::string err;
        if (OpenPickupModel::parseFromJsonString(
                std::string_view(entry.data, static_cast<std::size_t>(entry.size)), model, err)) {
            engine_.addModel(model);
            loadedNames.add(model.name);
        }
    }
    if (!loadedNames.isEmpty()) {
        modelDisplayNames_ = loadedNames;
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout OpenPickupAudioProcessor::createParameterLayout(
    const juce::StringArray& modelNames) {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ kParamBypass, 1 }, "Bypass", false));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ kParamMute, 1 }, "Output Mute", false));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ kParamSourceMode, 1 },
        "Source Guitar",
        juce::StringArray{
            "Default (Balanced)",
            "Humbucker",
            "Humbucker (Neck)",
            "Single-Coil",
            "P90 Soapbar",
            "Custom Calibrated",
            "Off (Direct)",
            "Single-Coil (Bright)"
        },
        0)); // Zero-setup Default out of the box!

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ kParamSourcePosition, 1 },
        "Source Position",
        juce::StringArray{ "Neck", "Middle", "Bridge" },
        0)); // Default Neck position (e.g., Humbucker Neck -> '62 S-Neck Glass)

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamSourceMatch, 1 },
        "Source Match",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f),
        100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ kParamSlotA, 1 }, "Target Pickup", modelNames, 0));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ kParamSlotB, 1 }, "Morph Target B", modelNames, 9));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamMorphX, 1 },
        "Morph A/B",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamMorphY, 1 },
        "Brightness",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 0.5f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ kParamTargetView, 1 },
        "Target Category",
        juce::StringArray{ "Single-Coil", "Humbucker", "Acoustic", "Pickup Map", "Custom Lab" },
        0));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ kParamMapMorphEnabled, 1 }, "Pickup Map Active", false));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamMapX, 1 },
        "Pickup Map X",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f),
        0.36f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamMapY, 1 },
        "Pickup Map Y",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.001f),
        0.89f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamCustomLowDb, 1 },
        "Custom Low Warmth",
        juce::NormalisableRange<float>(-6.0f, 6.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamCustomMidDb, 1 },
        "Custom Mid Voicing",
        juce::NormalisableRange<float>(-6.0f, 6.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamCustomResShift, 1 },
        "Custom Resonance",
        juce::NormalisableRange<float>(-100.0f, 100.0f, 1.0f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamNeuralMix, 1 },
        "Neural Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f),
        100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamBodyResonance, 1 },
        "Body Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamVirtualVolume, 1 },
        "Virtual Volume",
        juce::NormalisableRange<float>(0.0f, 10.0f, 0.05f),
        10.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamVirtualTone, 1 },
        "Virtual Tone",
        juce::NormalisableRange<float>(0.0f, 10.0f, 0.05f),
        10.0f));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ kParamPotResistance, 1 },
        "Potentiometer",
        juce::StringArray{ "Auto (Model)", "250 kOhm", "500 kOhm", "1 MOhm" },
        0));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamCablePf, 1 },
        "Cable Capacitance",
        juce::NormalisableRange<float>(100.0f, 1000.0f, 5.0f),
        450.0f,
        juce::AudioParameterFloatAttributes().withLabel("pF")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamInputTrimDb, 1 },
        "Input Trim",
        juce::NormalisableRange<float>(-18.0f, 18.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamNoiseGateDb, 1 },
        "Noise Gate",
        juce::NormalisableRange<float>(-96.0f, -30.0f, 0.5f),
        -96.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ kParamOutputGainDb, 1 },
        "Output Gain",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    return { params.begin(), params.end() };
}

EngineParameters OpenPickupAudioProcessor::readCurrentParameters() const noexcept {
    auto loadOr = [](const std::atomic<float>* p, float def) noexcept {
        return (p != nullptr) ? p->load(std::memory_order_relaxed) : def;
    };

    EngineParameters ep;
    ep.bypassed = loadOr(pBypass_, 0.0f) >= 0.5f;
    ep.muted = loadOr(pMute_, 0.0f) >= 0.5f;
    ep.sourceMode = static_cast<SourceMode>(std::clamp(static_cast<int>(std::lround(loadOr(pSourceMode_, 0.0f))), 0, 7));
    ep.sourcePosition = static_cast<SourcePosition>(std::clamp(static_cast<int>(std::lround(loadOr(pSourcePosition_, 0.0f))), 0, 2));
    ep.sourceMatch = std::clamp(loadOr(pSourceMatch_, 100.0f) * 0.01f, 0.0f, 1.0f);

    const int nModels = std::max(1, engine_.getNumModels());
    ep.slotAIndex = std::clamp(static_cast<int>(std::lround(loadOr(pSlotA_, 0.0f))), 0, nModels - 1);
    ep.slotBIndex = std::clamp(static_cast<int>(std::lround(loadOr(pSlotB_, 9.0f))), 0, nModels - 1);
    ep.morphX = std::clamp(loadOr(pMorphX_, 0.0f) * 0.01f, 0.0f, 1.0f);
    ep.morphY = std::clamp(loadOr(pMorphY_, 0.0f) * 0.01f, -1.0f, 1.0f);

    ep.mapMorphEnabled = loadOr(pMapMorphEnabled_, 0.0f) >= 0.5f;
    ep.mapX = std::clamp(loadOr(pMapX_, 0.36f), 0.0f, 1.0f);
    ep.mapY = std::clamp(loadOr(pMapY_, 0.89f), 0.0f, 1.0f);

    ep.customLowDb = std::clamp(loadOr(pCustomLowDb_, 0.0f), -6.0f, 6.0f);
    ep.customMidDb = std::clamp(loadOr(pCustomMidDb_, 0.0f), -6.0f, 6.0f);
    ep.customResonanceShift = std::clamp(loadOr(pCustomResShift_, 0.0f) * 0.01f, -1.0f, 1.0f);

    ep.neuralMix = std::clamp(loadOr(pNeuralMix_, 100.0f) * 0.01f, 0.0f, 1.0f);

    const float knobBody = std::clamp(loadOr(pBodyResonance_, 0.0f) * 0.01f, 0.0f, 1.0f);
    float defaultBody = 0.0f;
    if (ep.mapMorphEnabled) {
        std::array<OpenPickupEngine::MapBlendContribution, 4> top4{};
        const int cnt = engine_.computeMapBlendWeights(ep.mapX, ep.mapY, top4);
        for (int k = 0; k < cnt; ++k) {
            if (const auto* m = engine_.getModel(top4[static_cast<std::size_t>(k)].modelIndex)) {
                defaultBody += m->body.defaultMix * top4[static_cast<std::size_t>(k)].weight;
            }
        }
    } else {
        const auto* mA = engine_.getModel(ep.slotAIndex);
        const auto* mB = engine_.getModel(ep.slotBIndex);
        defaultBody = ((mA ? mA->body.defaultMix : 0.0f) * (1.0f - ep.morphX)) +
                      ((mB ? mB->body.defaultMix : 0.0f) * ep.morphX);
    }
    ep.bodyResonance = std::clamp(std::max(knobBody, defaultBody * (0.65f + 0.35f * knobBody)), 0.0f, 1.0f);

    ep.virtualVolume = std::clamp(loadOr(pVirtualVolume_, 10.0f) * 0.1f, 0.0f, 1.0f);
    ep.virtualTone = std::clamp(loadOr(pVirtualTone_, 10.0f) * 0.1f, 0.0f, 1.0f);

    const int potChoice = static_cast<int>(std::lround(loadOr(pPotResistance_, 0.0f)));
    if (potChoice == 1) ep.potKOhm = 250.0f;
    else if (potChoice == 2) ep.potKOhm = 500.0f;
    else if (potChoice == 3) ep.potKOhm = 1000.0f;
    else ep.potKOhm = -1.0f;

    ep.cablePf = std::clamp(loadOr(pCablePf_, 450.0f), 100.0f, 1000.0f);
    ep.inputTrimDb = std::clamp(loadOr(pInputTrimDb_, 0.0f), -18.0f, 18.0f);
    ep.noiseGateDb = std::clamp(loadOr(pNoiseGateDb_, -96.0f), -96.0f, -30.0f);
    ep.outputGainDb = std::clamp(loadOr(pOutputGainDb_, 0.0f), -24.0f, 12.0f);
    return ep;
}

void OpenPickupAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    engine_.prepare(sampleRate, samplesPerBlock);
    setLatencySamples(engine_.getLatencySamples());
    const auto ep = readCurrentParameters();
    if (ep.mapMorphEnabled) {
        engine_.syncNeuralWeightsForMap(ep.mapX, ep.mapY);
    } else {
        engine_.syncNeuralWeightsForSelection(ep.slotAIndex, ep.slotBIndex, ep.morphX);
    }
    lastDominantSlot_.store(ep.slotAIndex, std::memory_order_relaxed);
    engine_.updateParameters(ep, true);
}

void OpenPickupAudioProcessor::releaseResources() {
    engine_.reset();
}

bool OpenPickupAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto& mainOut = layouts.getMainOutputChannelSet();
    const auto& mainIn = layouts.getMainInputChannelSet();
    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo()) {
        return false;
    }
    return mainOut == mainIn;
}

void OpenPickupAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                            juce::MidiBuffer& midiMessages) {
    juce::ignoreUnused(midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();

    for (int ch = totalNumInputChannels; ch < totalNumOutputChannels; ++ch) {
        buffer.clear(ch, 0, buffer.getNumSamples());
    }

    const auto ep = readCurrentParameters();
    int dominantSlot = (ep.morphX < 0.5f) ? ep.slotAIndex : ep.slotBIndex;
    if (ep.mapMorphEnabled) {
        std::array<OpenPickupEngine::MapBlendContribution, 4> top4{};
        if (engine_.computeMapBlendWeights(ep.mapX, ep.mapY, top4) > 0 && top4[0].modelIndex >= 0) {
            dominantSlot = top4[0].modelIndex;
        }
    }
    if (dominantSlot != lastDominantSlot_.load(std::memory_order_relaxed)) {
        lastDominantSlot_.store(dominantSlot, std::memory_order_relaxed);
        triggerAsyncUpdate();
    }

    engine_.updateParameters(ep, false);
    engine_.process(buffer.getArrayOfWritePointers(),
                    juce::jmin(totalNumInputChannels, buffer.getNumChannels()),
                    buffer.getNumSamples());
}

void OpenPickupAudioProcessor::handleAsyncUpdate() {
    const auto ep = readCurrentParameters();
    if (ep.mapMorphEnabled) {
        engine_.syncNeuralWeightsForMap(ep.mapX, ep.mapY);
    } else {
        engine_.syncNeuralWeightsForSelection(ep.slotAIndex, ep.slotBIndex, ep.morphX);
    }
}

bool OpenPickupAudioProcessor::importOpmFile(const juce::File& file, juce::String& statusOut) {
    OpenPickupModel model;
    std::string err;
    if (!OpenPickupModel::parseFromFile(file.getFullPathName().toStdString(), model, err)) {
        statusOut = "Invalid .opm file: " + juce::String(err);
        return false;
    }

    if (model.kind == "calibration_profile" && model.hasCalibration) {
        statusOut = "Loaded profile metadata: " + juce::String(model.name);
        return true;
    }

    const int newIdx = engine_.addModel(model);
    modelDisplayNames_.add(model.name);
    engine_.syncNeuralWeightsForSelection(newIdx, newIdx, 0.0f);
    statusOut = "Imported .opm pickup model: " + juce::String(model.name) +
                (model.hasNeuralResidual ? " (with RTNeural GRU-16)" : " (Physical DSP)");
    return true;
}

bool OpenPickupAudioProcessor::exportCurrentOpmFile(const juce::File& file,
                                                    bool exportCalibrationOnly,
                                                    juce::String& statusOut) {
    std::string jsonText;
    if (exportCalibrationOnly) {
        const auto prof = engine_.calibration().getCustomProfile();
        if (!prof.isValid) {
            statusOut = "No custom calibrated guitar profile yet. Run the optional 10s calibration first.";
            return false;
        }
        jsonText = OpenPickupModel::serializeCalibrationProfile(
            prof, file.getFileNameWithoutExtension().toStdString(), "OpenPickup User");
    } else {
        const auto ep = readCurrentParameters();
        const auto* mA = engine_.getModel(ep.slotAIndex);
        const auto* mB = engine_.getModel(ep.slotBIndex);
        if (mA == nullptr || mB == nullptr) {
            statusOut = "No active model available to export.";
            return false;
        }
        auto morphed = OpenPickupModel::morph(*mA, *mB, ep.morphX, ep.morphY);
        morphed.pickup.lowShelfDb = std::clamp(morphed.pickup.lowShelfDb + ep.customLowDb, -12.0f, 12.0f);
        morphed.pickup.midVoicingDb = std::clamp(morphed.pickup.midVoicingDb + ep.customMidDb, -12.0f, 12.0f);
        morphed.pickup.inductanceH = std::clamp(morphed.pickup.inductanceH * std::pow(2.0f, -0.65f * ep.customResonanceShift), 0.35f, 12.0f);
        morphed.id = file.getFileNameWithoutExtension().toStdString();
        morphed.name = file.getFileNameWithoutExtension().toStdString();
        morphed.author = "OpenPickup User";
        morphed.license = "CC0-1.0";
        jsonText = OpenPickupModel::serializeToJsonString(morphed);
    }

    if (!file.replaceWithText(juce::String(jsonText))) {
        statusOut = "Could not write file: " + file.getFullPathName();
        return false;
    }
    statusOut = "Exported .opm successfully: " + file.getFileName();
    return true;
}

juce::AudioProcessorEditor* OpenPickupAudioProcessor::createEditor() {
    return new OpenPickupAudioProcessorEditor(*this);
}

void OpenPickupAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts_.copyState();
    if (auto xml = state.createXml()) {
        xml->setAttribute("activePresetName", presetManager_.getCurrentPresetName());
        copyXmlToBinary(*xml, destData);
    }
}

void OpenPickupAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes)) {
        const juce::String savedPreset = xml->getStringAttribute("activePresetName");
        xml->removeAttribute("activePresetName");
        if (auto* calElem = xml->getChildByName("CUSTOM_CALIBRATION")) {
            xml->removeChildElement(calElem, true);
        }

        if (xml->hasTagName(apvts_.state.getType())) {
            apvts_.replaceState(juce::ValueTree::fromXml(*xml));
            if (savedPreset.isNotEmpty()) {
                presetManager_.setCurrentPresetNameFromState(savedPreset);
            }
            const auto ep = readCurrentParameters();
            if (ep.mapMorphEnabled) {
                engine_.syncNeuralWeightsForMap(ep.mapX, ep.mapY);
            } else {
                engine_.syncNeuralWeightsForSelection(ep.slotAIndex, ep.slotBIndex, ep.morphX);
            }
            engine_.updateParameters(ep, true);
        }
    }
}

juce::AudioProcessorParameter* OpenPickupAudioProcessor::getBypassParameter() const {
    return apvts_.getParameter(kParamBypass);
}

void OpenPickupAudioProcessor::setStandaloneAudioCallbacks(std::function<void()> openSettingsFn,
                                                           std::function<juce::String()> statusSummaryFn) {
    const juce::ScopedLock sl(summaryLock_);
    openAudioSettingsCallback_ = std::move(openSettingsFn);
    audioHardwareStatusCallback_ = std::move(statusSummaryFn);
}

bool OpenPickupAudioProcessor::hasStandaloneAudioSettings() const noexcept {
    const juce::ScopedLock sl(summaryLock_);
    return static_cast<bool>(openAudioSettingsCallback_);
}

void OpenPickupAudioProcessor::openStandaloneAudioSettings() {
    std::function<void()> fn;
    {
        const juce::ScopedLock sl(summaryLock_);
        fn = openAudioSettingsCallback_;
    }
    if (fn) {
        fn();
    }
}

juce::String OpenPickupAudioProcessor::getAudioHardwareStatus() const {
    std::function<juce::String()> fn;
    {
        const juce::ScopedLock sl(summaryLock_);
        fn = audioHardwareStatusCallback_;
    }
    if (fn) {
        return fn();
    }
    const double sr = getSampleRate();
    if (sr > 0.0) {
        return juce::String::formatted("DAW Host  |  %.1f kHz  |  0.0 ms plugin latency", sr * 0.001);
    }
    return "DAW Host  |  0.0 ms plugin latency";
}

} // namespace openpickup

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new openpickup::OpenPickupAudioProcessor();
}

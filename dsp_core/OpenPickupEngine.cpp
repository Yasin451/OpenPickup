#include "dsp_core/OpenPickupEngine.h"

#include <algorithm>
#include <cmath>

namespace openpickup {

namespace {
float dbToLin(float db) noexcept {
    return std::pow(10.0f, db / 20.0f);
}
} // namespace

void OpenPickupEngine::prepare(double sampleRate, int maxBlockSize) {
    sampleRate_ = (sampleRate > 1000.0) ? sampleRate : 48000.0;
    maxBlockSize_ = std::max(maxBlockSize, 64);

    calibration_.prepare(sampleRate_);
    pickupDsp_.prepare(sampleRate_);
    neural_.prepare(sampleRate_);
    body_.prepare(sampleRate_);

    for (auto& buf : dryCopy_) {
        buf.assign(static_cast<std::size_t>(maxBlockSize_), 0.0f);
    }
    for (auto& buf : neutralCopy_) {
        buf.assign(static_cast<std::size_t>(maxBlockSize_), 0.0f);
    }

    inputTrimLin_.prepare(sampleRate_, 0.010);
    outputGainLin_.prepare(sampleRate_, 0.010);
    bypassWet_.prepare(sampleRate_, 0.010);
    muteGain_.prepare(sampleRate_, 0.010);
    inputTrimLin_.snap(1.0f);
    outputGainLin_.snap(1.0f);
    bypassWet_.snap(1.0f);
    muteGain_.snap(1.0f);

    gateAttackCoeff_ = std::exp(-1.0f / static_cast<float>(std::max(sampleRate_ * 0.002, 1.0)));
    gateReleaseCoeff_ = std::exp(-1.0f / static_cast<float>(std::max(sampleRate_ * 0.080, 1.0)));
    idleThresholdSamples_ = static_cast<int>(std::lround(sampleRate_ * 0.250));

    reset();
    if (!models_.empty()) {
        updateParameters(lastParams_, true);
    }
}

void OpenPickupEngine::reset() noexcept {
    calibration_.reset();
    pickupDsp_.reset();
    neural_.reset();
    body_.reset();
    gateEnv_ = 0.0f;
    gateGain_ = 1.0f;
    silentSampleCounter_ = 0;
    idleSleeping_.store(false, std::memory_order_relaxed);
    inputPeak_.store(0.0f, std::memory_order_relaxed);
    outputPeak_.store(0.0f, std::memory_order_relaxed);
}

void OpenPickupEngine::clearModels() {
    models_.clear();
    loadedNeuralModelIdx_ = -1;
    neural_.clearWeights();
}

int OpenPickupEngine::addModel(const OpenPickupModel& model) {
    models_.push_back(model);
    return static_cast<int>(models_.size()) - 1;
}

const OpenPickupModel* OpenPickupEngine::getModel(int index) const noexcept {
    if (index < 0 || index >= static_cast<int>(models_.size())) {
        return nullptr;
    }
    return &models_[static_cast<std::size_t>(index)];
}

int OpenPickupEngine::computeMapBlendWeights(float mapX,
                                             float mapY,
                                             std::array<MapBlendContribution, 4>& outTop4) const noexcept {
    outTop4 = {};
    if (models_.empty()) {
        return 0;
    }

    const float cx = std::clamp(mapX, 0.0f, 1.0f);
    const float cy = std::clamp(mapY, 0.0f, 1.0f);

    struct Candidate {
        int idx = -1;
        float distSq = 1e9f;
    };
    std::array<Candidate, 4> best{};
    int count = 0;

    for (int i = 0; i < static_cast<int>(models_.size()); ++i) {
        const auto& m = models_[static_cast<std::size_t>(i)];
        if (!m.showOnMap) {
            continue;
        }
        const float dx = m.mapX - cx;
        const float dy = m.mapY - cy;
        const float d2 = dx * dx + dy * dy;

        // Exact snap within tiny radius of a pickup marker
        if (d2 < 0.000225f) { // radius 0.015
            outTop4[0] = { i, 1.0f };
            return 1;
        }

        // Insert into sorted top-4 closest array (zero heap allocations)
        int pos = count;
        if (pos < 4) {
            ++count;
        } else if (d2 >= best[3].distSq) {
            continue;
        } else {
            pos = 3;
        }
        while (pos > 0 && d2 < best[static_cast<std::size_t>(pos - 1)].distSq) {
            best[static_cast<std::size_t>(pos)] = best[static_cast<std::size_t>(pos - 1)];
            --pos;
        }
        best[static_cast<std::size_t>(pos)] = { i, d2 };
    }

    if (count == 0) {
        outTop4[0] = { 0, 1.0f };
        return 1;
    }

    // Smooth Inverse-Distance-Weighting (IDW) across closest neighbors
    constexpr float kEps = 0.0020f;
    float weightSum = 0.0f;
    std::array<float, 4> rawW{};
    for (int k = 0; k < count; ++k) {
        rawW[static_cast<std::size_t>(k)] = 1.0f / std::pow(best[static_cast<std::size_t>(k)].distSq + kEps, 1.65f);
        weightSum += rawW[static_cast<std::size_t>(k)];
    }

    int outCount = 0;
    float keptSum = 0.0f;
    for (int k = 0; k < count; ++k) {
        const float wn = (weightSum > 1e-12f) ? (rawW[static_cast<std::size_t>(k)] / weightSum) : 0.0f;
        if (k == 0 || wn >= 0.03f) {
            outTop4[static_cast<std::size_t>(outCount)] = { best[static_cast<std::size_t>(k)].idx, wn };
            keptSum += wn;
            ++outCount;
        }
    }
    if (keptSum > 1e-12f) {
        for (int k = 0; k < outCount; ++k) {
            outTop4[static_cast<std::size_t>(k)].weight /= keptSum;
        }
    }
    return outCount;
}

void OpenPickupEngine::syncNeuralWeightsForSelection(int slotAIndex, int slotBIndex, float morphX) {
    if (models_.empty()) {
        return;
    }
    const int n = static_cast<int>(models_.size());
    const int idxA = std::clamp(slotAIndex, 0, n - 1);
    const int idxB = std::clamp(slotBIndex, 0, n - 1);
    const int dominant = (morphX < 0.5f) ? idxA : idxB;
    if (dominant == loadedNeuralModelIdx_) {
        return;
    }
    loadedNeuralModelIdx_ = dominant;
    const auto& m = models_[static_cast<std::size_t>(dominant)];
    std::string err;
    if (m.hasNeuralResidual && !m.neuralJsonText.empty()) {
        neural_.loadWeightsFromJson(m.neuralJsonText, err);
    } else {
        neural_.clearWeights();
    }
}

void OpenPickupEngine::syncNeuralWeightsForMap(float mapX, float mapY) {
    std::array<MapBlendContribution, 4> top4{};
    const int count = computeMapBlendWeights(mapX, mapY, top4);
    if (count > 0 && top4[0].modelIndex >= 0) {
        syncNeuralWeightsForSelection(top4[0].modelIndex, top4[0].modelIndex, 0.0f);
    }
}

void OpenPickupEngine::updateParameters(const EngineParameters& params, bool snap) noexcept {
    const float inTrim = dbToLin(std::clamp(params.inputTrimDb, -24.0f, 24.0f));
    const float outGain = dbToLin(std::clamp(params.outputGainDb, -24.0f, 24.0f));
    const float wetTarget = params.bypassed ? 0.0f : 1.0f;
    const float muteTarget = params.muted ? 0.0f : 1.0f;

    if (snap) {
        inputTrimLin_.snap(inTrim);
        outputGainLin_.snap(outGain);
        bypassWet_.snap(wetTarget);
        muteGain_.snap(muteTarget);
    } else {
        inputTrimLin_.setTarget(inTrim);
        outputGainLin_.setTarget(outGain);
        bypassWet_.setTarget(wetTarget);
        muteGain_.setTarget(muteTarget);
    }

    gateThresholdLin_ = (params.noiseGateDb <= -95.0f) ? 0.0f : dbToLin(params.noiseGateDb);
    calibration_.setSourceParameters(params.sourceMode, params.sourceMatch, snap);
    neural_.setNeuralMix(params.neuralMix, snap);

    const bool morphChanged =
        !hasAppliedParams_ || snap ||
        params.sourceMode != lastParams_.sourceMode ||
        params.sourcePosition != lastParams_.sourcePosition ||
        std::abs(params.sourceMatch - lastParams_.sourceMatch) > 1e-4f ||
        params.mapMorphEnabled != lastParams_.mapMorphEnabled ||
        params.slotAIndex != lastParams_.slotAIndex ||
        params.slotBIndex != lastParams_.slotBIndex ||
        std::abs(params.morphX - lastParams_.morphX) > 1e-4f ||
        std::abs(params.morphY - lastParams_.morphY) > 1e-4f ||
        std::abs(params.mapX - lastParams_.mapX) > 1e-4f ||
        std::abs(params.mapY - lastParams_.mapY) > 1e-4f ||
        std::abs(params.customLowDb - lastParams_.customLowDb) > 1e-3f ||
        std::abs(params.customMidDb - lastParams_.customMidDb) > 1e-3f ||
        std::abs(params.customResonanceShift - lastParams_.customResonanceShift) > 1e-4f ||
        std::abs(params.bodyResonance - lastParams_.bodyResonance) > 1e-4f ||
        std::abs(params.virtualVolume - lastParams_.virtualVolume) > 1e-4f ||
        std::abs(params.virtualTone - lastParams_.virtualTone) > 1e-4f ||
        std::abs(params.potKOhm - lastParams_.potKOhm) > 1e-3f ||
        std::abs(params.cablePf - lastParams_.cablePf) > 1e-2f;

    if (morphChanged && !models_.empty()) {
        // Build allocation-free list of (modelIndex, weight) contributors (either 2-slot or 2D Pickup Map IDW)
        std::array<MapBlendContribution, 4> blend{};
        int blendCount = 0;

        if (params.mapMorphEnabled) {
            blendCount = computeMapBlendWeights(params.mapX, params.mapY, blend);
        } else {
            const int n = static_cast<int>(models_.size());
            const int idxA = std::clamp(params.slotAIndex, 0, n - 1);
            const int idxB = std::clamp(params.slotBIndex, 0, n - 1);
            const float t = std::clamp(params.morphX, 0.0f, 1.0f);
            if (t <= 1e-4f || idxA == idxB) {
                blend[0] = { idxA, 1.0f };
                blendCount = 1;
            } else if (t >= 1.0f - 1e-4f) {
                blend[0] = { idxB, 1.0f };
                blendCount = 1;
            } else {
                blend[0] = { idxA, 1.0f - t };
                blend[1] = { idxB, t };
                blendCount = 2;
            }
        }

        // Pure POD weighted accumulation (zero std::string copies/allocations on audio thread!)
        PickupParams mp{};
        mp.inductanceH = 0.0f;
        mp.resistanceOhm = 0.0f;
        mp.coilCapPf = 0.0f;
        mp.eddyDamping = 0.0f;
        mp.defaultPotKOhm = 0.0f;
        mp.defaultCablePf = 0.0f;
        mp.lowShelfHz = 0.0f;
        mp.lowShelfDb = 0.0f;
        mp.midVoicingHz = 0.0f;
        mp.midVoicingQ = 0.0f;
        mp.midVoicingDb = 0.0f;
        mp.combNotchHz = 0.0f;
        mp.combNotchQ = 0.0f;
        mp.combNotchDb = 0.0f;
        mp.combHarmonicDb = 0.0f;
        mp.transientAmount = 0.0f;
        mp.magSaturation = 0.0f;
        mp.evenAsymmetry = 0.0f;
        mp.outputLevelDb = 0.0f;
        mp.positionNorm = 0.0f;
        mp.apertureWidth = 0.0f;

        BodyParams bp{};
        bp.defaultMix = 0.0f;
        bp.airResonanceHz = 0.0f;
        bp.airResonanceQ = 0.0f;
        bp.airResonanceDb = 0.0f;
        bp.woodShelfHz = 0.0f;
        bp.woodShelfDb = 0.0f;
        bp.numModes = 0;

        for (int k = 0; k < blendCount; ++k) {
            const auto& m = models_[static_cast<std::size_t>(blend[static_cast<std::size_t>(k)].modelIndex)];
            const float w = blend[static_cast<std::size_t>(k)].weight;
            mp.inductanceH += m.pickup.inductanceH * w;
            mp.resistanceOhm += m.pickup.resistanceOhm * w;
            mp.coilCapPf += m.pickup.coilCapPf * w;
            mp.eddyDamping += m.pickup.eddyDamping * w;
            mp.defaultPotKOhm += m.pickup.defaultPotKOhm * w;
            mp.defaultCablePf += m.pickup.defaultCablePf * w;
            mp.lowShelfHz += m.pickup.lowShelfHz * w;
            mp.lowShelfDb += m.pickup.lowShelfDb * w;
            mp.midVoicingHz += m.pickup.midVoicingHz * w;
            mp.midVoicingQ += m.pickup.midVoicingQ * w;
            mp.midVoicingDb += m.pickup.midVoicingDb * w;
            mp.combNotchHz += m.pickup.combNotchHz * w;
            mp.combNotchQ += m.pickup.combNotchQ * w;
            mp.combNotchDb += m.pickup.combNotchDb * w;
            mp.combHarmonicDb += m.pickup.combHarmonicDb * w;
            mp.transientAmount += m.pickup.transientAmount * w;
            mp.magSaturation += m.pickup.magSaturation * w;
            mp.evenAsymmetry += m.pickup.evenAsymmetry * w;
            mp.outputLevelDb += m.pickup.outputLevelDb * w;
            mp.positionNorm += m.pickup.positionNorm * w;
            mp.apertureWidth += m.pickup.apertureWidth * w;

            bp.defaultMix += m.body.defaultMix * w;
            bp.airResonanceHz += m.body.airResonanceHz * w;
            bp.airResonanceQ += m.body.airResonanceQ * w;
            bp.airResonanceDb += m.body.airResonanceDb * w;
            bp.woodShelfHz += m.body.woodShelfHz * w;
            bp.woodShelfDb += m.body.woodShelfDb * w;
            bp.numModes = std::max(bp.numModes, m.body.numModes);
        }

        // Apply Brightness / Contour (morphY) + Custom Lab fine voicing offsets
        const float y = std::clamp(params.morphY, -1.0f, 1.0f);
        if (std::abs(y) > 1e-4f) {
            mp.inductanceH = std::clamp(mp.inductanceH * std::pow(2.0f, -0.26f * y), 0.35f, 12.0f);
            mp.lowShelfDb = std::clamp(mp.lowShelfDb - 2.2f * y, -12.0f, 12.0f);
            mp.transientAmount = std::clamp(mp.transientAmount + 0.18f * y, -1.0f, 1.0f);
        }
        if (std::abs(params.customResonanceShift) > 1e-4f) {
            const float rs = std::clamp(params.customResonanceShift, -1.0f, 1.0f);
            mp.inductanceH = std::clamp(mp.inductanceH * std::pow(2.0f, -0.65f * rs), 0.35f, 12.0f);
        }
        if (std::abs(params.customLowDb) > 1e-3f) {
            mp.lowShelfDb = std::clamp(mp.lowShelfDb + params.customLowDb, -12.0f, 12.0f);
        }
        if (std::abs(params.customMidDb) > 1e-3f) {
            mp.midVoicingDb = std::clamp(mp.midVoicingDb + params.customMidDb, -12.0f, 12.0f);
        }

        CircuitParams cp;
        cp.potKOhm = params.potKOhm;
        cp.cablePf = params.cablePf;
        cp.virtualVolume = params.virtualVolume;
        cp.virtualTone = params.virtualTone;
        const SourceAcousticProfile srcProfile =
            calibration_.getActiveSourceProfile(params.sourceMode, params.sourcePosition, params.sourceMatch);
        pickupDsp_.setParameters(mp, cp, srcProfile, snap);

        for (int i = 0; i < bp.numModes && i < BodyParams::kMaxModes; ++i) {
            const auto idx = static_cast<std::size_t>(i);
            float fSum = 0.0f, qSum = 0.0f, gSum = 0.0f, activeW = 0.0f;
            for (int k = 0; k < blendCount; ++k) {
                const auto& m = models_[static_cast<std::size_t>(blend[static_cast<std::size_t>(k)].modelIndex)];
                const float w = blend[static_cast<std::size_t>(k)].weight;
                if (i < m.body.numModes) {
                    fSum += m.body.modes[idx].freqHz * w;
                    qSum += m.body.modes[idx].q * w;
                    gSum += m.body.modes[idx].gainDb * w;
                    activeW += w;
                }
            }
            if (activeW > 1e-4f) {
                bp.modes[idx].freqHz = fSum / activeW;
                bp.modes[idx].q = qSum / activeW;
                bp.modes[idx].gainDb = gSum; // attenuated proportionally by inactive models
            } else {
                bp.modes[idx] = { 300.0f, 3.0f, 0.0f };
            }
        }

        const float effectiveBodyMix = (params.bodyResonance >= 0.0f) ? params.bodyResonance : bp.defaultMix;
        body_.setParameters(bp, effectiveBodyMix, snap);
    }

    lastParams_ = params;
    hasAppliedParams_ = true;
}

void OpenPickupEngine::process(float* const* channels, int numChannels, int numSamples) noexcept {
    if (channels == nullptr || numChannels <= 0 || numSamples <= 0) {
        return;
    }

    const int clampedCh = std::min(numChannels, kMaxChannels);
    const int scratchCap = static_cast<int>(dryCopy_[0].size());
    if (scratchCap <= 0) {
        return;
    }

    // Process in sub-blocks <= scratchCap so oversized host blocks NEVER allocate!
    int offset = 0;
    while (offset < numSamples) {
        const int chunk = std::min(numSamples - offset, scratchCap);
        std::array<float*, kMaxChannels> chPtrs{};
        std::array<const float*, kMaxChannels> neutPtrs{};
        for (int ch = 0; ch < clampedCh; ++ch) {
            chPtrs[static_cast<std::size_t>(ch)] = (channels[ch] != nullptr) ? (channels[ch] + offset) : nullptr;
            neutPtrs[static_cast<std::size_t>(ch)] = neutralCopy_[static_cast<std::size_t>(ch)].data();
        }

        // Measure input peak & detect silence for Smart Idle Sleep
        float blockInPeak = 0.0f;
        for (int i = 0; i < chunk; ++i) {
            const float trim = inputTrimLin_.next();
            float sampleAbsMax = 0.0f;
            for (int ch = 0; ch < clampedCh; ++ch) {
                float* p = chPtrs[static_cast<std::size_t>(ch)];
                if (p == nullptr) continue;
                const float dryVal = p[i];
                dryCopy_[static_cast<std::size_t>(ch)][static_cast<std::size_t>(i)] = dryVal;
                const float trimmed = dryVal * trim;
                p[i] = trimmed;
                sampleAbsMax = std::max(sampleAbsMax, std::abs(trimmed));
            }
            blockInPeak = std::max(blockInPeak, sampleAbsMax);

            // Soft noise gate
            if (gateThresholdLin_ > 0.0f) {
                gateEnv_ = (sampleAbsMax > gateEnv_)
                               ? (gateAttackCoeff_ * gateEnv_ + (1.0f - gateAttackCoeff_) * sampleAbsMax)
                               : (gateReleaseCoeff_ * gateEnv_ + (1.0f - gateReleaseCoeff_) * sampleAbsMax);
                const float targetGate = (gateEnv_ >= gateThresholdLin_)
                                             ? 1.0f
                                             : std::clamp((gateEnv_ / std::max(gateThresholdLin_, 1e-6f)), 0.0f, 1.0f);
                gateGain_ = 0.992f * gateGain_ + 0.008f * targetGate;
                for (int ch = 0; ch < clampedCh; ++ch) {
                    if (chPtrs[static_cast<std::size_t>(ch)] != nullptr) {
                        chPtrs[static_cast<std::size_t>(ch)][i] *= gateGain_;
                    }
                }
            }
        }
        inputPeak_.store(blockInPeak, std::memory_order_relaxed);

        // Tap lock-free 10-second calibration capture BEFORE source neutralization
        if (calibration_.isCapturing()) {
            std::array<const float*, kMaxChannels> capPtrs{ chPtrs[0], chPtrs[1] };
            calibration_.pushCaptureSamples(capPtrs.data(), clampedCh, chunk);
        }

        // Smart Idle Sleep: if input is below -84 dBFS for >250 ms and not calibrating, skip heavy stages
        constexpr float kIdleSilenceThresh = 6.3e-5f; // ~ -84 dBFS
        if (blockInPeak < kIdleSilenceThresh && !calibration_.isCapturing()) {
            silentSampleCounter_ = std::min(silentSampleCounter_ + chunk, idleThresholdSamples_ + chunk);
        } else {
            if (silentSampleCounter_ >= idleThresholdSamples_) {
                // Waking from idle sleep cleanly
                idleSleeping_.store(false, std::memory_order_relaxed);
            }
            silentSampleCounter_ = 0;
        }

        const bool sleeping = (silentSampleCounter_ >= idleThresholdSamples_);
        idleSleeping_.store(sleeping, std::memory_order_relaxed);

        if (sleeping) {
            for (int i = 0; i < chunk; ++i) {
                (void)bypassWet_.next();
                (void)outputGainLin_.next();
                (void)muteGain_.next();
                for (int ch = 0; ch < clampedCh; ++ch) {
                    if (chPtrs[static_cast<std::size_t>(ch)] != nullptr) {
                        chPtrs[static_cast<std::size_t>(ch)][i] = 0.0f;
                    }
                }
            }
            outputPeak_.store(0.0f, std::memory_order_relaxed);
            offset += chunk;
            continue;
        }

        // Stage 2: Optional Source Compensation (Default Transparent / 1-Click Generic / Calibrated / Off)
        calibration_.process(chPtrs.data(), clampedCh, chunk);

        // Save neutral signal for RTNeural 2-channel residual input [x_neutral, y_dsp]
        for (int ch = 0; ch < clampedCh; ++ch) {
            if (chPtrs[static_cast<std::size_t>(ch)] != nullptr) {
                std::copy_n(chPtrs[static_cast<std::size_t>(ch)],
                            chunk,
                            neutralCopy_[static_cast<std::size_t>(ch)].data());
            }
        }

        // Stage 3: Physical Pickup & Position DSP (RLC + Comb + Transient + Mag Saturation)
        pickupDsp_.process(chPtrs.data(), clampedCh, chunk);

        // Stage 4: Lightweight Causal RTNeural GRU-16 Residual (0-sample latency)
        neural_.processInPlace(neutPtrs.data(), chPtrs.data(), clampedCh, chunk);

        // Stage 5: Body Resonator (Solid / Semi-Hollow / Hollowbody / Acoustic)
        if (body_.isActive()) {
            body_.process(chPtrs.data(), clampedCh, chunk);
        }

        // Stage 6: Output Gain + Click-Free Bypass Crossfade + Click-Free Output Mute + Scope Ring Buffer
        float blockOutPeak = 0.0f;
        int scopeIdx = scopeWritePos_.load(std::memory_order_relaxed);
        for (int i = 0; i < chunk; ++i) {
            const float wet = bypassWet_.next();
            const float outGain = outputGainLin_.next();
            const float muteMul = muteGain_.next();
            for (int ch = 0; ch < clampedCh; ++ch) {
                float* p = chPtrs[static_cast<std::size_t>(ch)];
                if (p == nullptr) continue;
                const float dry = dryCopy_[static_cast<std::size_t>(ch)][static_cast<std::size_t>(i)];
                const float processed = p[i] * outGain;
                const float y = (dry * (1.0f - wet) + processed * wet) * muteMul;
                p[i] = y;
                blockOutPeak = std::max(blockOutPeak, std::abs(y));
            }
            scopeIn_[static_cast<std::size_t>(scopeIdx)] = dryCopy_[0][static_cast<std::size_t>(i)];
            scopeOut_[static_cast<std::size_t>(scopeIdx)] = (chPtrs[0] != nullptr) ? chPtrs[0][i] : 0.0f;
            scopeIdx = (scopeIdx + 1) & (kScopeSize - 1);
        }
        scopeWritePos_.store(scopeIdx, std::memory_order_release);
        outputPeak_.store(blockOutPeak, std::memory_order_relaxed);

        offset += chunk;
    }
}

void OpenPickupEngine::copyScopeBuffers(std::array<float, kScopeSize>& inOut,
                                        std::array<float, kScopeSize>& outOut) const noexcept {
    const int pos = scopeWritePos_.load(std::memory_order_acquire);
    for (int i = 0; i < kScopeSize; ++i) {
        const int src = (pos + i) & (kScopeSize - 1);
        inOut[static_cast<std::size_t>(i)] = scopeIn_[static_cast<std::size_t>(src)];
        outOut[static_cast<std::size_t>(i)] = scopeOut_[static_cast<std::size_t>(src)];
    }
}

double OpenPickupEngine::getSourceNeutralizerDb(double freqHz) const noexcept {
    return calibration_.getMagnitudeDb(freqHz) + pickupDsp_.getSourceTransferMagnitudeDb(freqHz);
}

double OpenPickupEngine::getTargetPickupAndBodyDb(double freqHz) const noexcept {
    double db = pickupDsp_.getMagnitudeDb(freqHz);
    if (body_.isActive()) {
        db += body_.getMagnitudeDb(freqHz);
    }
    return db;
}

double OpenPickupEngine::getTotalMagnitudeDb(double freqHz) const noexcept {
    return calibration_.getMagnitudeDb(freqHz) + getTargetPickupAndBodyDb(freqHz);
}

} // namespace openpickup

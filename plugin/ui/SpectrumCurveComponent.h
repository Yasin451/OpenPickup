#pragma once

#include <array>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "dsp_core/OpenPickupEngine.h"

namespace openpickup {

/**
 * Live log-frequency Transfer Curve & Input/Output Real-Time FFT Display.
 * Renders:
 *   - Analytical Source Neutralizer curve (dashed amber)
 *   - Analytical Target Pickup + Morph + Circuit + Body curve (glowing cyan)
 *   - Live output audio spectrum overlay from lock-free engine scope buffer (emerald)
 */
class SpectrumCurveComponent final : public juce::Component,
                                     private juce::Timer {
public:
    explicit SpectrumCurveComponent(const OpenPickupEngine& engine);
    ~SpectrumCurveComponent() override;

    void setSampleRate(double sr) noexcept { sampleRate_ = (sr > 1000.0) ? sr : 48000.0; }
    void paint(juce::Graphics& g) override;

private:
    void timerCallback() override;
    void computeLiveSpectrum();

    static constexpr int kFftOrder = 10; // 1024 points matching OpenPickupEngine::kScopeSize
    static constexpr int kFftSize = 1 << kFftOrder;

    const OpenPickupEngine& engine_;
    double sampleRate_ = 48000.0;

    juce::dsp::FFT fft_{ kFftOrder };
    juce::dsp::WindowingFunction<float> window_{ kFftSize, juce::dsp::WindowingFunction<float>::hann };

    std::array<float, OpenPickupEngine::kScopeSize> scopeIn_{};
    std::array<float, OpenPickupEngine::kScopeSize> scopeOut_{};
    std::array<float, kFftSize * 2> fftBuf_{};
    std::array<float, kFftSize / 2> smoothedOutSpecDb_{};
    std::array<float, kFftSize / 2> smoothedInSpecDb_{};
};

} // namespace openpickup

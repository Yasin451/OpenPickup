#pragma once

#include <array>
#include <functional>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "dsp_core/OpenPickupEngine.h"

namespace openpickup {

/**
 * Interactive 2D Acoustic Pickup Map (all electric + piezo pickup models plotted
 * by real physical resonant brightness vs. output/warmth).
 *
 * - Click directly on any pickup icon to snap 100% cleanly onto that pickup.
 * - Click or drag anywhere on the map to continuously blend up to 4 neighboring
 *   pickups via real-time Inverse-Distance-Weighting (IDW) with 0 latency.
 */
class PickupMapComponent final : public juce::Component,
                                 private juce::Timer {
public:
    PickupMapComponent(const OpenPickupEngine& engine,
                       juce::AudioProcessorValueTreeState& apvts,
                       const juce::String& paramMapXId,
                       const juce::String& paramMapYId);
    ~PickupMapComponent() override;

    std::function<void()> onMapTouched;

    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

private:
    void timerCallback() override;
    void updateFromMouse(juce::Point<float> pos, bool allowSnapToIcon);
    [[nodiscard]] juce::Rectangle<float> getFieldBounds() const noexcept;
    [[nodiscard]] juce::Point<float> normToScreen(float nx, float ny) const noexcept;

    const OpenPickupEngine& engine_;
    juce::RangedAudioParameter* paramX_ = nullptr;
    juce::RangedAudioParameter* paramY_ = nullptr;

    float normX_ = 0.36f;
    float normY_ = 0.89f;
    bool dragging_ = false;
    juce::Image brandWatermark_;
};

} // namespace openpickup

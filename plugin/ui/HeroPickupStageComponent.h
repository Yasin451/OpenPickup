#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace openpickup {

/**
 * OpenPickup Signature Left-Side Luthier Guitar Bench Stage.
 * Renders a photorealistic Smoked Charcoal Flame-Maple burst guitar body
 * (or Satin Smoked Spruce for Acoustic models) with a large upright 3D Hero
 * Pickup resting directly beneath 6 realistic wound guitar strings.
 */
class HeroPickupStageComponent final : public juce::Component {
public:
    HeroPickupStageComponent() = default;

    void setPickupInfo(const juce::String& modelId,
                       const juce::String& displayName,
                       const juce::String& specBadge,
                       const juce::String& familyBadge);

    void paint(juce::Graphics& g) override;

private:
    void drawFlameMapleBackground(juce::Graphics& g, juce::Rectangle<float> area, bool acousticSpruce) const;
    void drawStringsOverStage(juce::Graphics& g, juce::Rectangle<float> area, float pickupCenterY, float pickupHeight, bool bronzeAcoustic) const;
    void drawScrew(juce::Graphics& g, float cx, float cy, float r, float angleRad) const;
    void drawHeroPickup(juce::Graphics& g, juce::Rectangle<float> stage) const;

    juce::String modelId_{ "single_vintage_60s" };
    juce::String displayName_{ "Single Vintage" };
    juce::String specBadge_{ "f0 4.46 kHz | Q 1.92 | 2.35 H" };
    juce::String familyBadge_{ "SINGLE-COIL" };
};

} // namespace openpickup

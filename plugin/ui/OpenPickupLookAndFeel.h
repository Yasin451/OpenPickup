#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace openpickup {

/**
 * OpenPickup Signature "Midnight Emerald & Titanium" Modern-Analog Palette.
 * Deep matte anodized graphite, brushed platinum-silver steel, and luminous
 * studio emerald/mint-teal LED accents.
 */
struct ModernAnalogPalette {
    // Deep matte anodized graphite & brushed titanium chassis
    static constexpr uint32_t bgVoid          = 0xff0b0e12;
    static constexpr uint32_t chassisDark     = 0xff12161c;
    static constexpr uint32_t chassisMid      = 0xff181e26;
    static constexpr uint32_t chassisRaised   = 0xff212933;
    static constexpr uint32_t chassisHover    = 0xff2a3441;
    static constexpr uint32_t borderSubtle    = 0xff28323e;
    static constexpr uint32_t borderBright    = 0xff3d4c5e;

    // Signature Midnight Emerald / Studio Mint-Teal primary analog accent
    static constexpr uint32_t accentBright    = 0xff5eead4; // Luminous mint-teal LED
    static constexpr uint32_t accentMid       = 0xff14b8a6; // Rich studio emerald-teal
    static constexpr uint32_t accentDark      = 0xff0d5c55; // Deep anodized teal trim

    // Brushed Platinum / Cool Titanium typography & hardware silver
    static constexpr uint32_t textPrimary     = 0xffeef4f8;
    static constexpr uint32_t textSecondary   = 0xffa4b4c6;
    static constexpr uint32_t textMuted       = 0xff66778a;

    // Secondary technical indicators (Source EQ comparison, Clip/Bypass, Scope)
    static constexpr uint32_t platinumIce     = 0xffcbd5e1;
    static constexpr uint32_t warmAmber       = 0xfff0b44c; // Subtle contrast for Source EQ / peak warning
    static constexpr uint32_t emeraldLed      = 0xff34d399; // Live active / ASIO / Map crosshair
    static constexpr uint32_t dangerRed       = 0xffef4444;
    static constexpr uint32_t scopeBg         = 0xff0a0f14;
};

namespace ModernAnalogDraw {
    void drawAnodizedPanel(juce::Graphics& g,
                           juce::Rectangle<float> bounds,
                           float cornerRadius = 8.0f,
                           bool recessed = false);

    void drawBrushedConsoleDeck(juce::Graphics& g,
                                juce::Rectangle<float> bounds,
                                float cornerRadius = 8.0f);

    void drawHexBolt(juce::Graphics& g, float cx, float cy, float radius);

    /**
     * Draws a crisp modern-analog vector silhouette icon for any pickup model,
     * source category, or view mode.
     */
    void drawPickupGlyph(juce::Graphics& g,
                         juce::Rectangle<float> bounds,
                         const juce::String& glyphId,
                         juce::Colour colour,
                         bool filledHighlight = false);
} // namespace ModernAnalogDraw

class OpenPickupLookAndFeel final : public juce::LookAndFeel_V4 {
public:
    OpenPickupLookAndFeel();

    void drawRotarySlider(juce::Graphics& g,
                          int x, int y, int width, int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override;

    void drawButtonBackground(juce::Graphics& g,
                              juce::Button& button,
                              const juce::Colour& backgroundColour,
                              bool shouldDrawButtonAsHighlighted,
                              bool shouldDrawButtonAsDown) override;

    void drawComboBox(juce::Graphics& g,
                      int width, int height,
                      bool isButtonDown,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox& box) override;

    juce::Font getComboBoxFont(juce::ComboBox& box) override;
    juce::Font getTextButtonFont(juce::TextButton& button, int buttonHeight) override;
    juce::Font getLabelFont(juce::Label& label) override;
};

} // namespace openpickup

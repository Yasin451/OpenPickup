#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "plugin/ui/OpenPickupLookAndFeel.h"

namespace openpickup {

/**
 * Midnight Emerald & Titanium Tactile Tile Button.
 * Supports two clean modes:
 *  - Horizontal Pill (`horizontalPill = true`): compact icon-left + label-right for the top FROM -> TO bar.
 *  - Card Tile (`horizontalPill = false`): centered silhouette + title + resonant frequency pill for the 3x3 grid.
 */
class IconTileButton final : public juce::Button {
public:
    IconTileButton(const juce::String& labelText,
                   const juce::String& glyphId,
                   bool horizontalPill = false)
        : juce::Button(labelText),
          labelText_(labelText),
          glyphId_(glyphId),
          horizontalPill_(horizontalPill) {
        setClickingTogglesState(false);
    }

    void setTileInfo(const juce::String& labelText, const juce::String& glyphId) {
        if (labelText_ != labelText || glyphId_ != glyphId) {
            labelText_ = labelText;
            glyphId_ = glyphId;
            repaint();
        }
    }

    void setActive(bool isActive) {
        if (active_ != isActive) {
            active_ = isActive;
            repaint();
        }
    }

    [[nodiscard]] bool isActive() const noexcept { return active_; }

    void setSubCaption(const juce::String& sub) {
        if (subCaption_ != sub) {
            subCaption_ = sub;
            repaint();
        }
    }

    void paintButton(juce::Graphics& g, bool isHighlighted, bool isDown) override {
        const auto b = getLocalBounds().toFloat().reduced(1.4f);

        if (active_) {
            juce::ColourGradient activeBg(juce::Colour(ModernAnalogPalette::accentMid).withAlpha(0.24f),
                                          b.getX(), b.getY(),
                                          juce::Colour(ModernAnalogPalette::chassisRaised),
                                          b.getX(), b.getBottom(), false);
            g.setGradientFill(activeBg);
            g.fillRoundedRectangle(b, 6.0f);

            g.setColour(juce::Colour(ModernAnalogPalette::accentBright).withAlpha(0.88f));
            g.drawRoundedRectangle(b, 6.0f, 1.3f);

            // Crisp mint-teal active indicator bar
            const auto led = horizontalPill_
                                 ? juce::Rectangle<float>(b.getCentreX() - b.getWidth() * 0.24f, b.getBottom() - 2.6f, b.getWidth() * 0.48f, 2.0f)
                                 : juce::Rectangle<float>(b.getX() + 8.0f, b.getY() + 8.0f, 5.5f, 5.5f);
            g.setColour(juce::Colour(ModernAnalogPalette::accentBright));
            if (horizontalPill_) g.fillRoundedRectangle(led, 1.0f);
            else g.fillEllipse(led);
        } else {
            const auto bgCol = isDown
                                   ? juce::Colour(ModernAnalogPalette::bgVoid)
                                   : (isHighlighted
                                          ? juce::Colour(ModernAnalogPalette::chassisHover)
                                          : juce::Colour(ModernAnalogPalette::chassisMid).withAlpha(0.90f));
            g.setColour(bgCol);
            g.fillRoundedRectangle(b, 6.0f);
            g.setColour(juce::Colour(isHighlighted ? ModernAnalogPalette::borderBright
                                                   : ModernAnalogPalette::borderSubtle).withAlpha(0.82f));
            g.drawRoundedRectangle(b, 6.0f, 0.9f);
        }

        const auto iconCol = active_
                                 ? juce::Colour(ModernAnalogPalette::accentBright)
                                 : (isHighlighted
                                        ? juce::Colour(ModernAnalogPalette::textPrimary)
                                        : juce::Colour(ModernAnalogPalette::platinumIce).withAlpha(0.76f));

        if (horizontalPill_) {
            auto inner = b.reduced(4.0f, 4.0f);
            const auto iconBox = inner.removeFromLeft(15.0f).reduced(0.5f, 1.0f);
            ModernAnalogDraw::drawPickupGlyph(g, iconBox, glyphId_, iconCol, active_);
            inner.removeFromLeft(3.0f);
            g.setFont(juce::FontOptions(9.3f, active_ ? juce::Font::bold : juce::Font::plain));
            g.setColour(active_ ? juce::Colour(ModernAnalogPalette::textPrimary)
                                : juce::Colour(ModernAnalogPalette::textSecondary));
            g.drawText(labelText_, inner, juce::Justification::centredLeft, true);
            return;
        }

        auto inner = b.reduced(6.0f, 6.0f);
        const float textH = subCaption_.isNotEmpty() ? 27.0f : 16.0f;
        auto textArea = inner.removeFromBottom(textH);
        const auto iconArea = inner.reduced(4.0f, 2.0f);

        ModernAnalogDraw::drawPickupGlyph(g, iconArea, glyphId_, iconCol, active_);

        g.setFont(juce::FontOptions(10.8f, active_ ? juce::Font::bold : juce::Font::plain));
        g.setColour(active_ ? juce::Colour(ModernAnalogPalette::textPrimary)
                            : juce::Colour(ModernAnalogPalette::textSecondary));
        if (subCaption_.isNotEmpty()) {
            g.drawText(labelText_, textArea.removeFromTop(14.0f), juce::Justification::centred, true);
            g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
            g.setColour(active_ ? juce::Colour(ModernAnalogPalette::accentBright)
                                : juce::Colour(ModernAnalogPalette::textMuted));
            g.drawText(subCaption_, textArea, juce::Justification::centred, true);
        } else {
            g.drawText(labelText_, textArea, juce::Justification::centred, true);
        }
    }

private:
    juce::String labelText_;
    juce::String glyphId_;
    juce::String subCaption_;
    bool horizontalPill_ = false;
    bool active_ = false;
};

/**
 * Sleek segmented 3-way hardware switch pill for Source Pickup Position (NECK | MID | BRIDGE).
 */
class PositionSegmentButton final : public juce::Button {
public:
    explicit PositionSegmentButton(const juce::String& labelText)
        : juce::Button(labelText), labelText_(labelText) {
        setClickingTogglesState(false);
    }

    void setActive(bool isActive) {
        if (active_ != isActive) {
            active_ = isActive;
            repaint();
        }
    }

    void paintButton(juce::Graphics& g, bool isHighlighted, bool isDown) override {
        const auto b = getLocalBounds().toFloat().reduced(1.0f, 2.0f);
        if (active_) {
            juce::ColourGradient grad(juce::Colour(ModernAnalogPalette::warmAmber).withAlpha(0.28f),
                                      b.getX(), b.getY(),
                                      juce::Colour(ModernAnalogPalette::chassisRaised),
                                      b.getX(), b.getBottom(), false);
            g.setGradientFill(grad);
            g.fillRoundedRectangle(b, 5.0f);
            g.setColour(juce::Colour(ModernAnalogPalette::warmAmber).withAlpha(0.92f));
            g.drawRoundedRectangle(b, 5.0f, 1.25f);

            const juce::Rectangle<float> led(b.getCentreX() - b.getWidth() * 0.28f, b.getBottom() - 2.4f,
                                             b.getWidth() * 0.56f, 1.9f);
            g.fillRoundedRectangle(led, 1.0f);
        } else {
            g.setColour(isDown ? juce::Colour(ModernAnalogPalette::bgVoid)
                               : (isHighlighted ? juce::Colour(ModernAnalogPalette::chassisHover)
                                                : juce::Colour(ModernAnalogPalette::chassisMid)));
            g.fillRoundedRectangle(b, 5.0f);
            g.setColour(juce::Colour(isHighlighted ? ModernAnalogPalette::borderBright
                                                   : ModernAnalogPalette::borderSubtle));
            g.drawRoundedRectangle(b, 5.0f, 0.85f);
        }

        g.setFont(juce::FontOptions(8.9f, active_ ? juce::Font::bold : juce::Font::plain));
        g.setColour(active_ ? juce::Colour(ModernAnalogPalette::textPrimary)
                            : juce::Colour(ModernAnalogPalette::textSecondary));
        g.drawText(labelText_, b, juce::Justification::centred, false);
    }

private:
    juce::String labelText_;
    bool active_ = false;
};

/**
 * Sleek illuminated Modern-Analog Power / Bypass LED Switch.
 */
class PowerLedButton final : public juce::ToggleButton {
public:
    PowerLedButton() {
        setClickingTogglesState(true);
    }

    void paintButton(juce::Graphics& g, bool isHighlighted, bool) override {
        const auto b = getLocalBounds().toFloat().reduced(1.5f);
        const auto c = b.getCentre();
        const float r = juce::jmin(b.getWidth(), b.getHeight()) * 0.48f;
        const bool bypassed = getToggleState();
        const auto ledCol = bypassed ? juce::Colour(ModernAnalogPalette::dangerRed).withAlpha(0.75f)
                                     : juce::Colour(ModernAnalogPalette::accentBright);

        juce::ColourGradient housing(juce::Colour(isHighlighted ? ModernAnalogPalette::chassisHover : ModernAnalogPalette::chassisRaised),
                                     b.getX(), b.getY(),
                                     juce::Colour(ModernAnalogPalette::bgVoid),
                                     b.getRight(), b.getBottom(), false);
        g.setGradientFill(housing);
        g.fillRoundedRectangle(b, 6.0f);
        g.setColour(ledCol.withAlpha(bypassed ? 0.35f : 0.72f));
        g.drawRoundedRectangle(b, 6.0f, 1.15f);

        if (!bypassed) {
            juce::ColourGradient glow(ledCol.withAlpha(0.32f), c.x, c.y,
                                      ledCol.withAlpha(0.0f), c.x + r * 0.95f, c.y, true);
            g.setGradientFill(glow);
            g.fillEllipse(c.x - r * 0.95f, c.y - r * 0.95f, r * 1.9f, r * 1.9f);
        }

        const float symR = r * 0.44f;
        juce::Path arc;
        arc.addCentredArc(c.x, c.y + 0.5f, symR, symR, 0.0f, 0.62f, 5.66f, true);
        g.setColour(ledCol);
        g.strokePath(arc, juce::PathStrokeType(1.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.drawLine(c.x, c.y - symR * 1.18f, c.x, c.y - symR * 0.05f, 1.9f);
    }
};

/**
 * Standalone-Only Illuminated "Hear Myself" Monitor Toggle Switch.
 * NOTE: Toggle state is bound to APVTS `mute` (false = Hear Myself ON / audible, true = Hear Myself OFF / muted).
 */
class HearMyselfLedButton final : public juce::ToggleButton {
public:
    HearMyselfLedButton() {
        setClickingTogglesState(true);
    }

    void paintButton(juce::Graphics& g, bool isHighlighted, bool) override {
        const auto b = getLocalBounds().toFloat().reduced(1.2f);
        // Bound to kParamMute: toggleState == false means Hear Myself is ON!
        const bool monitoringOn = !getToggleState();

        if (monitoringOn) {
            juce::ColourGradient grad(juce::Colour(ModernAnalogPalette::accentMid).withAlpha(0.28f),
                                      b.getX(), b.getY(),
                                      juce::Colour(ModernAnalogPalette::chassisRaised),
                                      b.getX(), b.getBottom(), false);
            g.setGradientFill(grad);
            g.fillRoundedRectangle(b, 6.0f);
            g.setColour(juce::Colour(ModernAnalogPalette::accentBright).withAlpha(0.90f));
            g.drawRoundedRectangle(b, 6.0f, 1.25f);
        } else {
            g.setColour(juce::Colour(isHighlighted ? ModernAnalogPalette::chassisHover
                                                   : ModernAnalogPalette::bgVoid).withAlpha(0.92f));
            g.fillRoundedRectangle(b, 6.0f);
            g.setColour(juce::Colour(isHighlighted ? ModernAnalogPalette::borderBright
                                                   : ModernAnalogPalette::borderSubtle));
            g.drawRoundedRectangle(b, 6.0f, 1.0f);
        }

        // Crisp headphones / speaker monitor glyph on left
        auto inner = b.reduced(6.0f, 4.0f);
        const auto iconBox = inner.removeFromLeft(15.0f);
        const float cy = iconBox.getCentreY();
        const float ix = iconBox.getX();
        const auto col = monitoringOn ? juce::Colour(ModernAnalogPalette::accentBright)
                                      : juce::Colour(ModernAnalogPalette::textMuted);

        juce::Path speaker;
        speaker.startNewSubPath(ix + 1.0f, cy - 2.4f);
        speaker.lineTo(ix + 4.0f, cy - 2.4f);
        speaker.lineTo(ix + 7.4f, cy - 5.2f);
        speaker.lineTo(ix + 7.4f, cy + 5.2f);
        speaker.lineTo(ix + 4.0f, cy + 2.4f);
        speaker.lineTo(ix + 1.0f, cy + 2.4f);
        speaker.closeSubPath();
        g.setColour(col);
        g.fillPath(speaker);

        if (monitoringOn) {
            juce::Path wave;
            wave.addCentredArc(ix + 7.4f, cy, 4.0f, 4.0f, 0.0f, 0.85f, 2.29f, true);
            g.strokePath(wave, juce::PathStrokeType(1.35f));
        } else {
            g.drawLine(ix + 9.4f, cy - 3.0f, ix + 13.6f, cy + 3.0f, 1.5f);
            g.drawLine(ix + 13.6f, cy - 3.0f, ix + 9.4f, cy + 3.0f, 1.5f);
        }

        inner.removeFromLeft(2.0f);
        g.setFont(juce::FontOptions(8.9f, juce::Font::bold));
        g.setColour(monitoringOn ? juce::Colour(ModernAnalogPalette::textPrimary)
                                 : juce::Colour(ModernAnalogPalette::textMuted));
        g.drawText("Hear Myself", inner, juce::Justification::centredLeft, false);
    }
};

/**
 * Interactive Recessed OLED Preset Display Button (click to open Factory/User preset browser).
 */
class PresetDisplayButton final : public juce::Button {
public:
    PresetDisplayButton() : juce::Button("Preset") {
        setClickingTogglesState(false);
    }

    void setDisplayText(const juce::String& title, const juce::String& subtitle) {
        if (title_ != title || subtitle_ != subtitle) {
            title_ = title;
            subtitle_ = subtitle;
            repaint();
        }
    }

    void paintButton(juce::Graphics& g, bool isHighlighted, bool isDown) override {
        const auto b = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(isDown ? juce::Colour(ModernAnalogPalette::bgVoid)
                           : (isHighlighted ? juce::Colour(0xff131922)
                                            : juce::Colour(ModernAnalogPalette::bgVoid).withAlpha(0.88f)));
        g.fillRoundedRectangle(b, 5.0f);
        g.setColour(juce::Colour(isHighlighted ? ModernAnalogPalette::accentBright
                                               : ModernAnalogPalette::borderSubtle).withAlpha(isHighlighted ? 0.72f : 0.85f));
        g.drawRoundedRectangle(b, 5.0f, 0.9f);

        auto txt = b.reduced(8.0f, 2.5f);
        const auto chevBox = txt.removeFromRight(14.0f);

        g.setFont(juce::FontOptions(11.6f, juce::Font::bold));
        g.setColour(juce::Colour(ModernAnalogPalette::textPrimary));
        g.drawText(title_, txt.removeFromTop(16.0f), juce::Justification::centred, true);

        g.setFont(juce::FontOptions(8.9f));
        g.setColour(juce::Colour(ModernAnalogPalette::accentBright).withAlpha(0.90f));
        g.drawText(subtitle_, txt, juce::Justification::centred, true);

        // Dropdown chevron on right
        const float cx = chevBox.getCentreX();
        const float cy = chevBox.getCentreY();
        juce::Path chev;
        chev.startNewSubPath(cx - 3.8f, cy - 1.8f);
        chev.lineTo(cx, cy + 2.4f);
        chev.lineTo(cx + 3.8f, cy - 1.8f);
        g.setColour(juce::Colour(isHighlighted ? ModernAnalogPalette::accentBright
                                               : ModernAnalogPalette::textMuted));
        g.strokePath(chev, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

private:
    juce::String title_{ "HB Neck -> '62 S-Neck Glass" };
    juce::String subtitle_{ "FROM HB Neck -> f0 4.37 kHz | Q 2.02" };
};

} // namespace openpickup

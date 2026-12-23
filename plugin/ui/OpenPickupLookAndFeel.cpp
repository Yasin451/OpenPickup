#include "plugin/ui/OpenPickupLookAndFeel.h"

#include <cmath>
#include <numbers>

namespace openpickup {

namespace ModernAnalogDraw {

void drawAnodizedPanel(juce::Graphics& g,
                       juce::Rectangle<float> bounds,
                       float cornerRadius,
                       bool recessed) {
    if (recessed) {
        juce::ColourGradient grad(juce::Colour(ModernAnalogPalette::bgVoid), bounds.getX(), bounds.getY(),
                                  juce::Colour(ModernAnalogPalette::chassisDark), bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(bounds, cornerRadius);
        g.setColour(juce::Colours::black.withAlpha(0.48f));
        g.drawRoundedRectangle(bounds.reduced(0.6f), cornerRadius, 1.2f);
        g.setColour(juce::Colour(ModernAnalogPalette::borderSubtle).withAlpha(0.75f));
        g.drawRoundedRectangle(bounds, cornerRadius, 0.9f);
    } else {
        juce::ColourGradient grad(juce::Colour(ModernAnalogPalette::chassisRaised), bounds.getX(), bounds.getY(),
                                  juce::Colour(ModernAnalogPalette::chassisDark), bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(bounds, cornerRadius);

        g.setColour(juce::Colours::white.withAlpha(0.06f));
        g.drawHorizontalLine(static_cast<int>(bounds.getY()) + 1,
                             bounds.getX() + cornerRadius, bounds.getRight() - cornerRadius);

        g.setColour(juce::Colour(ModernAnalogPalette::borderSubtle));
        g.drawRoundedRectangle(bounds.reduced(0.5f), cornerRadius, 1.0f);
    }
}

void drawBrushedConsoleDeck(juce::Graphics& g,
                            juce::Rectangle<float> bounds,
                            float cornerRadius) {
    // Sleek full-width brushed dark-titanium console strip with fine horizontal grain
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillRoundedRectangle(bounds.translated(0.0f, 2.0f), cornerRadius);

    juce::ColourGradient deck(juce::Colour(0xff26303c), bounds.getX(), bounds.getY(),
                              juce::Colour(0xff141920), bounds.getX(), bounds.getBottom(), false);
    g.setGradientFill(deck);
    g.fillRoundedRectangle(bounds, cornerRadius);

    g.saveState();
    juce::Path clip;
    clip.addRoundedRectangle(bounds, cornerRadius);
    g.reduceClipRegion(clip);
    for (float y = bounds.getY() + 1.5f; y < bounds.getBottom(); y += 2.5f) {
        g.setColour((static_cast<int>(y) % 2 == 0 ? juce::Colours::white : juce::Colours::black).withAlpha(0.022f));
        g.drawHorizontalLine(static_cast<int>(y), bounds.getX(), bounds.getRight());
    }
    g.restoreState();

    // Subtle top emerald-platinum hairline accent lip
    g.setColour(juce::Colour(ModernAnalogPalette::accentBright).withAlpha(0.22f));
    g.drawHorizontalLine(static_cast<int>(bounds.getY()) + 1,
                         bounds.getX() + cornerRadius, bounds.getRight() - cornerRadius);

    g.setColour(juce::Colour(ModernAnalogPalette::borderBright).withAlpha(0.75f));
    g.drawRoundedRectangle(bounds.reduced(0.5f), cornerRadius, 1.0f);

    // 4 machined micro hex bolts on console deck corners
    const float inset = 9.0f;
    drawHexBolt(g, bounds.getX() + inset, bounds.getY() + inset, 2.8f);
    drawHexBolt(g, bounds.getRight() - inset, bounds.getY() + inset, 2.8f);
    drawHexBolt(g, bounds.getX() + inset, bounds.getBottom() - inset, 2.8f);
    drawHexBolt(g, bounds.getRight() - inset, bounds.getBottom() - inset, 2.8f);
}

void drawHexBolt(juce::Graphics& g, float cx, float cy, float radius) {
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillEllipse(cx - radius - 0.6f, cy - radius - 0.4f, (radius + 0.6f) * 2.0f, (radius + 0.6f) * 2.0f);

    juce::ColourGradient rim(juce::Colour(0xff526072), cx - radius, cy - radius,
                             juce::Colour(0xff1a2028), cx + radius, cy + radius, false);
    g.setGradientFill(rim);
    g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

    juce::Path hex;
    const float hr = radius * 0.55f;
    for (int i = 0; i < 6; ++i) {
        const float a = static_cast<float>(i) * (std::numbers::pi_v<float> / 3.0f);
        const float px = cx + std::cos(a) * hr;
        const float py = cy + std::sin(a) * hr;
        if (i == 0) hex.startNewSubPath(px, py);
        else hex.lineTo(px, py);
    }
    hex.closeSubPath();
    g.setColour(juce::Colour(0xff0b0e12));
    g.fillPath(hex);
}

void drawPickupGlyph(juce::Graphics& g,
                     juce::Rectangle<float> bounds,
                     const juce::String& glyphId,
                     juce::Colour colour,
                     bool filledHighlight) {
    const auto id = glyphId.toLowerCase();
    const float cx = bounds.getCentreX();
    const float cy = bounds.getCentreY();
    const float h = bounds.getHeight();
    const float w = bounds.getWidth();
    const float strokeW = filledHighlight ? 1.55f : 1.25f;
    const auto fillCol = colour.withAlpha(filledHighlight ? 0.28f : 0.14f);
    const auto holeCol = juce::Colour(ModernAnalogPalette::bgVoid);

    auto drawPoleColumn = [&](float px, float topY, float botY, float pr, bool solidPoles) {
        for (int i = 0; i < 6; ++i) {
            const float py = topY + (static_cast<float>(i) / 5.0f) * (botY - topY);
            g.setColour(solidPoles ? colour : holeCol);
            g.fillEllipse(px - pr, py - pr, pr * 2.0f, pr * 2.0f);
            if (!solidPoles) {
                g.setColour(colour.withAlpha(0.75f));
                g.drawEllipse(px - pr, py - pr, pr * 2.0f, pr * 2.0f, 0.7f);
            }
        }
    };

    if (id == "default" || id == "off") {
        const float r = juce::jmin(w, h) * 0.38f;
        g.setColour(fillCol);
        g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);
        g.setColour(colour);
        g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, strokeW);
        juce::Path wave;
        wave.startNewSubPath(cx - r * 0.62f, cy);
        wave.cubicTo(cx - r * 0.25f, cy - r * 0.65f, cx + r * 0.25f, cy + r * 0.65f, cx + r * 0.62f, cy);
        g.strokePath(wave, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        return;
    }

    if (id == "calibrate") {
        const float r = juce::jmin(w, h) * 0.36f;
        g.setColour(colour);
        g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, strokeW);
        g.drawEllipse(cx - r * 0.48f, cy - r * 0.48f, r * 0.96f, r * 0.96f, 0.9f);
        g.drawLine(cx - r * 1.25f, cy, cx - r * 0.55f, cy, 1.1f);
        g.drawLine(cx + r * 0.55f, cy, cx + r * 1.25f, cy, 1.1f);
        g.drawLine(cx, cy - r * 1.25f, cx, cy - r * 0.55f, 1.1f);
        g.drawLine(cx, cy + r * 0.55f, cx, cy + r * 1.25f, 1.1f);
        g.fillEllipse(cx - 1.8f, cy - 1.8f, 3.6f, 3.6f);
        return;
    }

    if (id == "map" || id == "pickup_map") {
        const float r = juce::jmin(w, h) * 0.38f;
        g.setColour(colour.withAlpha(0.32f));
        g.drawEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f, 1.0f);
        g.drawLine(cx - r, cy, cx + r, cy, 0.85f);
        g.drawLine(cx, cy - r, cx, cy + r, 0.85f);
        g.setColour(colour);
        const std::pair<float, float> pts[] = {
            { -0.45f, -0.50f }, { 0.48f, -0.30f }, { -0.35f, 0.42f }, { 0.38f, 0.48f }
        };
        for (const auto& pt : pts) {
            g.fillEllipse(cx + pt.first * r - 1.9f, cy + pt.second * r - 1.9f, 3.8f, 3.8f);
        }
        g.setColour(juce::Colour(ModernAnalogPalette::accentBright));
        g.drawEllipse(cx - 3.2f, cy - 3.2f, 6.4f, 6.4f, 1.3f);
        return;
    }

    if (id == "custom" || id == "custom_lab") {
        const float spanX = juce::jmin(w * 0.66f, 20.0f);
        const float trackH = juce::jmin(h * 0.74f, 22.0f);
        const float vals[3] = { 0.25f, 0.72f, 0.42f };
        for (int i = 0; i < 3; ++i) {
            const float x = cx + (static_cast<float>(i) - 1.0f) * (spanX * 0.5f);
            const float topY = cy - trackH * 0.5f;
            const float botY = cy + trackH * 0.5f;
            g.setColour(colour.withAlpha(0.45f));
            g.drawLine(x, topY, x, botY, 1.3f);
            const float ky = topY + vals[i] * trackH;
            g.setColour(colour);
            g.fillRoundedRectangle(x - 2.8f, ky - 2.0f, 5.6f, 4.0f, 1.2f);
        }
        return;
    }

    if (id.contains("acoustic") && !id.contains("piezo")) {
        const float bodyR = juce::jmin(w, h) * 0.38f;
        g.setColour(fillCol);
        g.fillEllipse(cx - bodyR, cy - bodyR, bodyR * 2.0f, bodyR * 2.0f);
        g.setColour(colour);
        g.drawEllipse(cx - bodyR, cy - bodyR, bodyR * 2.0f, bodyR * 2.0f, strokeW);
        const float holeR = bodyR * 0.46f;
        g.setColour(holeCol);
        g.fillEllipse(cx - holeR, cy - holeR * 1.15f, holeR * 2.0f, holeR * 2.0f);
        g.setColour(colour);
        g.drawEllipse(cx - holeR, cy - holeR * 1.15f, holeR * 2.0f, holeR * 2.0f, 1.0f);
        g.fillRoundedRectangle(cx - bodyR * 0.48f, cy + bodyR * 0.44f, bodyR * 0.96f, 2.6f, 1.1f);
        return;
    }

    if (id.contains("piezo")) {
        const float bw = juce::jmin(w * 0.26f, 7.5f);
        const float bh = juce::jmin(h * 0.82f, 34.0f);
        const juce::Rectangle<float> bar(cx - bw * 0.5f, cy - bh * 0.5f, bw, bh);
        g.setColour(fillCol);
        g.fillRoundedRectangle(bar, 2.5f);
        g.setColour(colour);
        g.drawRoundedRectangle(bar, 2.5f, strokeW);
        g.drawLine(cx, bar.getY() + 3.0f, cx, bar.getBottom() - 3.0f, 1.3f);
        return;
    }

    if (id.contains("pos2") || id.contains("bridge_mid") || id.contains("pos4") || id.contains("neck_mid")) {
        const bool slanted = id.contains("pos2") || id.contains("bridge_mid");
        const float cw = juce::jmin(w * 0.28f, 9.5f);
        const float ch = juce::jmin(h * 0.78f, 34.0f);
        const float dx = cw * 0.92f;
        const float pr = juce::jmax(1.0f, cw * 0.16f);

        auto drawOne = [&](float ox, float angleRad) {
            g.saveState();
            g.addTransform(juce::AffineTransform::rotation(angleRad, ox, cy));
            const juce::Rectangle<float> r(ox - cw * 0.5f, cy - ch * 0.5f, cw, ch);
            g.setColour(fillCol);
            g.fillRoundedRectangle(r, cw * 0.45f);
            g.setColour(colour);
            g.drawRoundedRectangle(r, cw * 0.45f, strokeW);
            drawPoleColumn(ox, r.getY() + 4.5f, r.getBottom() - 4.5f, pr, false);
            g.restoreState();
        };

        drawOne(cx - dx, slanted ? -0.18f : 0.0f);
        drawOne(cx + dx, 0.0f);
        g.setColour(colour);
        g.drawLine(cx - 2.2f, cy, cx + 2.2f, cy, 1.2f);
        g.drawLine(cx, cy - 2.2f, cx, cy + 2.2f, 1.2f);
        return;
    }

    if (id.contains("p90")) {
        const float bw = juce::jmin(w * 0.48f, 14.5f);
        const float bh = juce::jmin(h * 0.80f, 34.0f);
        const juce::Rectangle<float> box(cx - bw * 0.5f, cy - bh * 0.5f, bw, bh);
        g.setColour(fillCol);
        g.fillRoundedRectangle(box, 3.0f);
        g.setColour(colour);
        g.drawRoundedRectangle(box, 3.0f, strokeW);
        drawPoleColumn(cx, box.getY() + 4.5f, box.getBottom() - 4.5f, juce::jmax(1.2f, bw * 0.12f), false);
        return;
    }

    if (id.contains("hb_") || id == "humbucker") {
        const float bw = juce::jmin(w * 0.60f, 20.0f);
        const float bh = juce::jmin(h * 0.80f, 34.0f);
        const juce::Rectangle<float> box(cx - bw * 0.5f, cy - bh * 0.5f, bw, bh);
        const float leftX = box.getX() + bw * 0.27f;
        const float rightX = box.getRight() - bw * 0.27f;
        const float pr = juce::jmax(1.0f, bw * 0.085f);

        if (id.contains("rails")) {
            g.setColour(fillCol);
            g.fillRoundedRectangle(box, 3.5f);
            g.setColour(colour);
            g.drawRoundedRectangle(box, 3.5f, strokeW);
            g.fillRoundedRectangle(leftX - 1.3f, box.getY() + 3.5f, 2.6f, bh - 7.0f, 1.2f);
            g.fillRoundedRectangle(rightX - 1.3f, box.getY() + 3.5f, 2.6f, bh - 7.0f, 1.2f);
            return;
        }

        if (id.contains("active")) {
            g.setColour(colour.withAlpha(filledHighlight ? 0.55f : 0.26f));
            g.fillRoundedRectangle(box, 2.8f);
            g.setColour(colour);
            g.drawRoundedRectangle(box, 2.8f, strokeW);
            g.drawLine(box.getX() + 3.0f, box.getBottom() - 4.0f, box.getRight() - 3.0f, box.getBottom() - 4.0f, 1.0f);
            return;
        }

        if (id.contains("bright") || id.contains("filter")) {
            const auto leftCoil = box.withWidth(bw * 0.45f);
            const auto rightCoil = box.withLeft(box.getRight() - bw * 0.45f);
            g.setColour(fillCol);
            g.fillRoundedRectangle(leftCoil, 3.0f);
            g.fillRoundedRectangle(rightCoil, 3.0f);
            g.setColour(colour);
            g.drawRoundedRectangle(leftCoil, 3.0f, strokeW);
            g.drawRoundedRectangle(rightCoil, 3.0f, strokeW);
            g.drawLine(leftX, box.getY() + 5.0f, leftX, box.getBottom() - 5.0f, 1.1f);
            g.drawLine(rightX, box.getY() + 5.0f, rightX, box.getBottom() - 5.0f, 1.1f);
            return;
        }

        if (id.contains("paf") || id.contains("jazz") || id.contains("wide")) {
            g.setColour(fillCol);
            g.fillRoundedRectangle(box, 3.2f);
            g.setColour(colour);
            g.drawRoundedRectangle(box, 3.2f, strokeW);
            if (id.contains("wide")) {
                for (int i = 0; i < 6; ++i) {
                    const float py = box.getY() + 4.5f + (static_cast<float>(i) / 5.0f) * (bh - 9.0f);
                    const float px = (i < 3) ? leftX : rightX;
                    g.setColour(colour);
                    g.fillEllipse(px - pr, py - pr, pr * 2.0f, pr * 2.0f);
                }
            } else {
                drawPoleColumn(leftX, box.getY() + 4.5f, box.getBottom() - 4.5f, pr, false);
                if (id.contains("paf")) {
                    g.setColour(colour.withAlpha(0.35f));
                    for (int i = 0; i < 6; ++i) {
                        const float py = box.getY() + 4.5f + (static_cast<float>(i) / 5.0f) * (bh - 9.0f);
                        g.fillEllipse(rightX - pr * 0.7f, py - pr * 0.7f, pr * 1.4f, pr * 1.4f);
                    }
                }
            }
            return;
        }

        const auto leftBob = box.withWidth(bw * 0.48f);
        const auto rightBob = box.withLeft(box.getRight() - bw * 0.48f);
        const float r = leftBob.getWidth() * 0.42f;

        if (id.contains("split")) {
            g.setColour(colour.withAlpha(filledHighlight ? 0.45f : 0.25f));
            g.fillRoundedRectangle(leftBob, r);
            g.setColour(colour);
            g.drawRoundedRectangle(leftBob, r, strokeW);
            drawPoleColumn(leftX, box.getY() + 4.5f, box.getBottom() - 4.5f, pr, false);
            g.setColour(colour.withAlpha(0.32f));
            g.drawRoundedRectangle(rightBob, r, 0.9f);
            return;
        }

        g.setColour(fillCol);
        g.fillRoundedRectangle(leftBob, r);
        g.setColour(id.contains("modern") ? colour.withAlpha(filledHighlight ? 0.55f : 0.28f) : fillCol);
        g.fillRoundedRectangle(rightBob, r);
        g.setColour(colour);
        g.drawRoundedRectangle(leftBob, r, strokeW);
        g.drawRoundedRectangle(rightBob, r, strokeW);
        drawPoleColumn(leftX, box.getY() + 4.5f, box.getBottom() - 4.5f, pr, false);
        drawPoleColumn(rightX, box.getY() + 4.5f, box.getBottom() - 4.5f, pr, false);
        return;
    }

    // Single-Coil family silhouettes
    const float cw = juce::jmin(w * 0.36f, 11.5f);
    const float ch = juce::jmin(h * 0.82f, 34.0f);
    const float pr = juce::jmax(1.0f, cw * 0.16f);

    const bool slanted = id.contains("twang_bridge") || id.contains("bright") || id.contains("active");
    g.saveState();
    if (slanted) {
        g.addTransform(juce::AffineTransform::rotation(-0.14f, cx, cy));
    }
    const juce::Rectangle<float> box(cx - cw * 0.5f, cy - ch * 0.5f, cw, ch);
    const float r = cw * 0.48f;

    if (id.contains("twang_neck")) {
        const auto slim = box.reduced(1.2f, 2.0f);
        g.setColour(fillCol);
        g.fillRoundedRectangle(slim, slim.getWidth() * 0.45f);
        g.setColour(colour);
        g.drawRoundedRectangle(slim, slim.getWidth() * 0.45f, strokeW);
        g.drawLine(cx, slim.getY() + 3.5f, cx, slim.getBottom() - 3.5f, 0.9f);
    } else {
        g.setColour(fillCol);
        g.fillRoundedRectangle(box, r);
        g.setColour(colour);
        g.drawRoundedRectangle(box, r, strokeW);
        drawPoleColumn(cx, box.getY() + 4.5f, box.getBottom() - 4.5f, pr, false);
    }
    g.restoreState();
}

} // namespace ModernAnalogDraw

OpenPickupLookAndFeel::OpenPickupLookAndFeel() {
    setColour(juce::ResizableWindow::backgroundColourId, juce::Colour(ModernAnalogPalette::bgVoid));
    setColour(juce::Label::textColourId, juce::Colour(ModernAnalogPalette::textPrimary));
    setColour(juce::Slider::textBoxTextColourId, juce::Colour(ModernAnalogPalette::textPrimary));
    setColour(juce::Slider::textBoxOutlineColourId, juce::Colour(ModernAnalogPalette::borderSubtle));
    setColour(juce::Slider::textBoxBackgroundColourId, juce::Colour(ModernAnalogPalette::bgVoid));
    setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(ModernAnalogPalette::accentBright));

    setColour(juce::ComboBox::backgroundColourId, juce::Colour(ModernAnalogPalette::chassisDark));
    setColour(juce::ComboBox::outlineColourId, juce::Colour(ModernAnalogPalette::borderBright));
    setColour(juce::ComboBox::textColourId, juce::Colour(ModernAnalogPalette::textPrimary));
    setColour(juce::ComboBox::arrowColourId, juce::Colour(ModernAnalogPalette::accentBright));

    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(ModernAnalogPalette::chassisMid));
    setColour(juce::PopupMenu::textColourId, juce::Colour(ModernAnalogPalette::textPrimary));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(ModernAnalogPalette::accentMid).withAlpha(0.28f));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colour(ModernAnalogPalette::accentBright));

    setColour(juce::TextButton::buttonColourId, juce::Colour(ModernAnalogPalette::chassisRaised));
    setColour(juce::TextButton::buttonOnColourId, juce::Colour(ModernAnalogPalette::accentMid));
    setColour(juce::TextButton::textColourOffId, juce::Colour(ModernAnalogPalette::textPrimary));
    setColour(juce::TextButton::textColourOnId, juce::Colour(ModernAnalogPalette::bgVoid));
}

void OpenPickupLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                             int x, int y, int width, int height,
                                             float sliderPos,
                                             float rotaryStartAngle,
                                             float rotaryEndAngle,
                                             juce::Slider& slider) {
    const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                               static_cast<float>(width), static_cast<float>(height)).reduced(2.0f);
    const auto centre = bounds.getCentre();
    const float maxR = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
    const juce::String style = slider.getProperties().getWithDefault("knobStyle", "studio").toString();

    if (style == "guitar") {
        // Tactile 3D Modern Machined Satin-Black & Platinum Guitar Speed-Knob with Mint-Teal Scale Pips
        const float dotR = maxR - 2.0f;
        const float knobR = maxR * 0.76f;

        for (int i = 0; i <= 10; ++i) {
            const float frac = static_cast<float>(i) / 10.0f;
            const float a = rotaryStartAngle + frac * (rotaryEndAngle - rotaryStartAngle) - std::numbers::pi_v<float> * 0.5f;
            const bool lit = (frac <= sliderPos + 0.02f);
            const float px = centre.x + std::cos(a) * dotR;
            const float py = centre.y + std::sin(a) * dotR;
            const float pr = (i == 0 || i == 5 || i == 10) ? 1.85f : 1.25f;
            g.setColour(lit ? juce::Colour(ModernAnalogPalette::accentBright)
                            : juce::Colour(ModernAnalogPalette::textMuted).withAlpha(0.45f));
            g.fillEllipse(px - pr, py - pr, pr * 2.0f, pr * 2.0f);
        }

        // Cast drop shadow onto brushed titanium deck
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillEllipse(centre.x - knobR + 2.2f, centre.y - knobR + 4.0f, knobR * 2.0f, knobR * 2.0f);

        // Glossy machined dark graphite outer beveled skirt
        juce::ColourGradient skirt(juce::Colour(0xff424c5a), centre.x - knobR * 0.65f, centre.y - knobR * 0.75f,
                                   juce::Colour(0xff0b0e12), centre.x + knobR * 0.75f, centre.y + knobR * 0.85f, false);
        g.setGradientFill(skirt);
        g.fillEllipse(centre.x - knobR, centre.y - knobR, knobR * 2.0f, knobR * 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.20f));
        g.drawEllipse(centre.x - knobR + 0.7f, centre.y - knobR + 0.7f, (knobR - 0.7f) * 2.0f, (knobR - 0.7f) * 2.0f, 0.9f);

        // Knurled 12-facet tactile grip ring
        const float bodyR = knobR * 0.84f;
        juce::Path grip;
        constexpr int kFlutes = 12;
        constexpr int kSteps = 60;
        for (int i = 0; i <= kSteps; ++i) {
            const float theta = (static_cast<float>(i) / static_cast<float>(kSteps)) * 2.0f * std::numbers::pi_v<float>;
            const float rr = bodyR * (1.0f + 0.032f * std::cos(static_cast<float>(kFlutes) * theta));
            const float px = centre.x + std::cos(theta + angle) * rr;
            const float py = centre.y + std::sin(theta + angle) * rr;
            if (i == 0) grip.startNewSubPath(px, py);
            else grip.lineTo(px, py);
        }
        grip.closeSubPath();
        juce::ColourGradient bodyGrad(juce::Colour(0xff2c343f), centre.x - bodyR * 0.6f, centre.y - bodyR * 0.7f,
                                      juce::Colour(0xff10141a), centre.x + bodyR * 0.7f, centre.y + bodyR * 0.8f, false);
        g.setGradientFill(bodyGrad);
        g.fillPath(grip);

        // Brushed platinum chamfer ring & concave dark titanium center cap
        const float capR = knobR * 0.60f;
        juce::ColourGradient capGrad(juce::Colour(0xff1c232c), centre.x - capR, centre.y - capR,
                                     juce::Colour(0xff303b48), centre.x + capR, centre.y + capR, false);
        g.setGradientFill(capGrad);
        g.fillEllipse(centre.x - capR, centre.y - capR, capR * 2.0f, capR * 2.0f);
        g.setColour(juce::Colour(ModernAnalogPalette::platinumIce).withAlpha(0.42f));
        g.drawEllipse(centre.x - capR, centre.y - capR, capR * 2.0f, capR * 2.0f, 1.0f);

        // Luminous mint-platinum pointer indicator
        juce::Path ptr;
        const float pw = juce::jmax(2.2f, knobR * 0.095f);
        ptr.addRoundedRectangle(-pw * 0.5f, -knobR + 2.0f, pw, knobR * 0.56f, pw * 0.45f);
        ptr.applyTransform(juce::AffineTransform::rotation(angle).translated(centre.x, centre.y));
        g.setColour(juce::Colour(ModernAnalogPalette::accentBright));
        g.fillPath(ptr);
        return;
    }

    // "studio" Machined Brushed-Titanium Rotary Knob with Luminous Emerald/Platinum LED Arc
    const float arcR = maxR - 2.5f;
    const float knobR = maxR * 0.72f;
    const auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);
    const bool bipolar = static_cast<bool>(slider.getProperties().getWithDefault("bipolar", false));

    juce::Path track;
    track.addCentredArc(centre.x, centre.y, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(juce::Colour(ModernAnalogPalette::borderSubtle));
    g.strokePath(track, juce::PathStrokeType(2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float originNorm = static_cast<float>(slider.getProperties().getWithDefault("bipolarOrigin", 0.5f));
    const float arcStart = bipolar ? (rotaryStartAngle + originNorm * (rotaryEndAngle - rotaryStartAngle))
                                   : rotaryStartAngle;
    if (std::abs(angle - arcStart) > 0.01f) {
        juce::Path valArc;
        valArc.addCentredArc(centre.x, centre.y, arcR, arcR, 0.0f,
                             juce::jmin(arcStart, angle), juce::jmax(arcStart, angle), true);
        g.setColour(accent.withAlpha(0.28f));
        g.strokePath(valArc, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(accent);
        g.strokePath(valArc, juce::PathStrokeType(2.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillEllipse(centre.x - knobR + 1.5f, centre.y - knobR + 2.5f, knobR * 2.0f, knobR * 2.0f);

    juce::ColourGradient cap(juce::Colour(0xff3a4554), centre.x - knobR * 0.7f, centre.y - knobR * 0.7f,
                             juce::Colour(0xff141920), centre.x + knobR * 0.8f, centre.y + knobR * 0.8f, false);
    g.setGradientFill(cap);
    g.fillEllipse(centre.x - knobR, centre.y - knobR, knobR * 2.0f, knobR * 2.0f);
    g.setColour(juce::Colours::white.withAlpha(0.16f));
    g.drawEllipse(centre.x - knobR + 0.6f, centre.y - knobR + 0.6f, (knobR - 0.6f) * 2.0f, (knobR - 0.6f) * 2.0f, 0.9f);

    const float innerR = knobR * 0.72f;
    g.setColour(juce::Colours::black.withAlpha(0.32f));
    g.drawEllipse(centre.x - innerR, centre.y - innerR, innerR * 2.0f, innerR * 2.0f, 0.8f);

    juce::Path ptr;
    const float pw = juce::jmax(1.8f, knobR * 0.11f);
    ptr.addRoundedRectangle(-pw * 0.5f, -knobR + 2.2f, pw, knobR * 0.55f, pw * 0.45f);
    ptr.applyTransform(juce::AffineTransform::rotation(angle).translated(centre.x, centre.y));
    g.setColour(accent.brighter(0.20f));
    g.fillPath(ptr);
}

void OpenPickupLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                                 juce::Button& button,
                                                 const juce::Colour& backgroundColour,
                                                 bool isHighlighted,
                                                 bool isDown) {
    const auto bounds = button.getLocalBounds().toFloat().reduced(0.6f);
    auto topCol = backgroundColour.brighter(isHighlighted ? 0.12f : 0.04f);
    auto botCol = backgroundColour.darker(0.14f);
    if (isDown) {
        std::swap(topCol, botCol);
    }

    juce::ColourGradient grad(topCol, bounds.getX(), bounds.getY(),
                              botCol, bounds.getX(), bounds.getBottom(), false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(bounds, 5.0f);

    g.setColour(button.getToggleState()
                    ? juce::Colour(ModernAnalogPalette::accentBright)
                    : juce::Colour(ModernAnalogPalette::borderBright));
    g.drawRoundedRectangle(bounds, 5.0f, 1.0f);
}

void OpenPickupLookAndFeel::drawComboBox(juce::Graphics& g,
                                         int width, int height,
                                         bool,
                                         int, int, int, int,
                                         juce::ComboBox& box) {
    const auto bounds = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.6f);
    const auto bg = box.findColour(juce::ComboBox::backgroundColourId);
    juce::ColourGradient grad(bg.brighter(0.05f), bounds.getX(), bounds.getY(),
                              bg.darker(0.10f), bounds.getX(), bounds.getBottom(), false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(bounds, 5.0f);

    g.setColour(box.findColour(juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle(bounds, 5.0f, 1.0f);

    const float cx = static_cast<float>(width) - 13.0f;
    const float cy = static_cast<float>(height) * 0.5f;
    juce::Path arrow;
    arrow.startNewSubPath(cx - 3.8f, cy - 1.8f);
    arrow.lineTo(cx, cy + 2.4f);
    arrow.lineTo(cx + 3.8f, cy - 1.8f);
    g.setColour(box.findColour(juce::ComboBox::arrowColourId));
    g.strokePath(arrow, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font OpenPickupLookAndFeel::getComboBoxFont(juce::ComboBox&) {
    return juce::Font(juce::FontOptions(11.5f, juce::Font::bold));
}

juce::Font OpenPickupLookAndFeel::getTextButtonFont(juce::TextButton&, int) {
    return juce::Font(juce::FontOptions(11.0f, juce::Font::bold));
}

juce::Font OpenPickupLookAndFeel::getLabelFont(juce::Label& label) {
    return label.getFont();
}

} // namespace openpickup

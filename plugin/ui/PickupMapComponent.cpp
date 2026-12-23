#include "plugin/ui/PickupMapComponent.h"
#include "plugin/ui/OpenPickupLookAndFeel.h"
#include "OpenPickupAssetsBinaryData.h"

#include <algorithm>
#include <cmath>

namespace openpickup {

PickupMapComponent::PickupMapComponent(const OpenPickupEngine& engine,
                                       juce::AudioProcessorValueTreeState& apvts,
                                       const juce::String& paramMapXId,
                                       const juce::String& paramMapYId)
    : engine_(engine),
      paramX_(apvts.getParameter(paramMapXId)),
      paramY_(apvts.getParameter(paramMapYId)) {
    if (paramX_ != nullptr) normX_ = paramX_->getValue();
    if (paramY_ != nullptr) normY_ = paramY_->getValue();
    brandWatermark_ = juce::ImageCache::getFromMemory(
        openpickup_assets::openpickup_mark_png,
        openpickup_assets::openpickup_mark_pngSize);
    startTimerHz(30);
}

PickupMapComponent::~PickupMapComponent() {
    stopTimer();
}

juce::Rectangle<float> PickupMapComponent::getFieldBounds() const noexcept {
    return getLocalBounds().toFloat().reduced(20.0f, 28.0f).withTrimmedBottom(12.0f);
}

juce::Point<float> PickupMapComponent::normToScreen(float nx, float ny) const noexcept {
    const auto field = getFieldBounds();
    return {
        field.getX() + std::clamp(nx, 0.0f, 1.0f) * field.getWidth(),
        field.getBottom() - std::clamp(ny, 0.0f, 1.0f) * field.getHeight()
    };
}

void PickupMapComponent::paint(juce::Graphics& g) {
    const auto outer = getLocalBounds().toFloat().reduced(2.0f);
    ModernAnalogDraw::drawAnodizedPanel(g, outer, 8.0f, true);

    const auto field = getFieldBounds();
    const auto centre = field.getCentre();

    // Fine architectural radar coordinate grid
    g.setColour(juce::Colour(ModernAnalogPalette::borderSubtle).withAlpha(0.36f));
    for (int i = 1; i < 8; ++i) {
        const float frac = static_cast<float>(i) / 8.0f;
        g.drawVerticalLine(static_cast<int>(field.getX() + field.getWidth() * frac), field.getY(), field.getBottom());
    }
    for (int i = 1; i < 4; ++i) {
        const float frac = static_cast<float>(i) / 4.0f;
        g.drawHorizontalLine(static_cast<int>(field.getY() + field.getHeight() * frac), field.getX(), field.getRight());
    }

    // Subtle concentric Midnight Emerald contour rings + OpenPickup brand watermark
    g.setColour(juce::Colour(ModernAnalogPalette::accentMid).withAlpha(0.08f));
    for (float rScale : { 0.25f, 0.52f, 0.80f }) {
        const float rx = field.getWidth() * 0.5f * rScale;
        const float ry = field.getHeight() * 0.5f * rScale;
        g.drawEllipse(centre.x - rx, centre.y - ry, rx * 2.0f, ry * 2.0f, 1.0f);
    }
    if (brandWatermark_.isValid()) {
        const float wmW = juce::jmin(field.getWidth() * 0.38f, 340.0f);
        const float wmH = wmW * (static_cast<float>(brandWatermark_.getHeight()) /
                                 static_cast<float>(std::max(1, brandWatermark_.getWidth())));
        g.setOpacity(0.075f);
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        g.drawImage(brandWatermark_,
                    juce::Rectangle<float>(centre.x - wmW * 0.5f, centre.y - wmH * 0.5f, wmW, wmH));
        g.setOpacity(1.0f);
    }

    // Header & axis captions
    g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
    g.setColour(juce::Colour(ModernAnalogPalette::accentBright));
    g.drawText("2D ACOUSTIC PICKUP MAP  -  CLICK ANY PICKUP OR DRAG TO MORPH",
               outer.reduced(12.0f, 6.0f).removeFromTop(16.0f), juce::Justification::centredLeft);

    g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
    g.setColour(juce::Colour(ModernAnalogPalette::textMuted).withAlpha(0.78f));
    g.drawText("BRIGHT / GLASSY (HIGH f0)", outer.reduced(12.0f, 6.0f).removeFromTop(16.0f), juce::Justification::centredRight);
    g.drawText("VINTAGE / OPEN  <--->  HIGH-OUTPUT / WIDE",
               outer.reduced(12.0f, 5.0f).removeFromBottom(16.0f), juce::Justification::centredRight);

    std::array<OpenPickupEngine::MapBlendContribution, 4> top4{};
    const int blendCount = engine_.computeMapBlendWeights(normX_, normY_, top4);
    const auto cursorPt = normToScreen(normX_, normY_);

    auto weightOf = [&](int idx) noexcept -> float {
        for (int k = 0; k < blendCount; ++k) {
            if (top4[static_cast<std::size_t>(k)].modelIndex == idx) {
                return top4[static_cast<std::size_t>(k)].weight;
            }
        }
        return 0.0f;
    };

    // 1. Luminous mint-teal tether lines from crosshair to active neighbors
    for (int k = 0; k < blendCount; ++k) {
        const auto& contrib = top4[static_cast<std::size_t>(k)];
        if (const auto* m = engine_.getModel(contrib.modelIndex)) {
            const auto pt = normToScreen(m->mapX, m->mapY);
            g.setColour(juce::Colour(ModernAnalogPalette::accentBright).withAlpha(0.18f + 0.56f * contrib.weight));
            g.drawLine(cursorPt.x, cursorPt.y, pt.x, pt.y, 1.0f + 1.8f * contrib.weight);
        }
    }

    // 2. All mapped pickup nodes (platinum inactive -> glowing mint-teal active)
    const int nModels = engine_.getNumModels();
    for (int i = 0; i < nModels; ++i) {
        const auto* m = engine_.getModel(i);
        if (m == nullptr || !m->showOnMap) {
            continue;
        }
        const auto pt = normToScreen(m->mapX, m->mapY);
        const float w = weightOf(i);
        const bool active = (w > 0.04f);

        if (active) {
            juce::ColourGradient nodeHalo(juce::Colour(ModernAnalogPalette::accentMid).withAlpha(0.32f * w),
                                          pt.x, pt.y,
                                          juce::Colours::transparentBlack,
                                          pt.x + 30.0f, pt.y, true);
            g.setGradientFill(nodeHalo);
            g.fillEllipse(pt.x - 30.0f, pt.y - 30.0f, 60.0f, 60.0f);
        }

        const auto iconCol = active
                                 ? juce::Colour(ModernAnalogPalette::platinumIce)
                                       .interpolatedWith(juce::Colour(ModernAnalogPalette::accentBright), std::min(1.0f, 0.35f + w))
                                 : juce::Colour(ModernAnalogPalette::platinumIce).withAlpha(0.66f);

        const juce::Rectangle<float> glyphRect(pt.x - 14.0f, pt.y - 16.0f, 28.0f, 30.0f);
        ModernAnalogDraw::drawPickupGlyph(g, glyphRect, m->id, iconCol, active);

        g.setFont(juce::FontOptions(active ? 10.4f : 9.6f, active ? juce::Font::bold : juce::Font::plain));
        g.setColour(active ? juce::Colour(ModernAnalogPalette::textPrimary)
                           : juce::Colour(ModernAnalogPalette::textSecondary).withAlpha(0.86f));
        g.drawText(m->name,
                   static_cast<int>(pt.x) - 58, static_cast<int>(pt.y) + 15, 116, 14,
                   juce::Justification::centred, true);
    }

    // 3. Precision Warm-Platinum & Mint Crosshair
    const auto crossCol = juce::Colour(ModernAnalogPalette::accentBright);
    juce::ColourGradient crossHalo(crossCol.withAlpha(0.36f), cursorPt.x, cursorPt.y,
                                   crossCol.withAlpha(0.0f), cursorPt.x + 24.0f, cursorPt.y, true);
    g.setGradientFill(crossHalo);
    g.fillEllipse(cursorPt.x - 24.0f, cursorPt.y - 24.0f, 48.0f, 48.0f);

    g.setColour(crossCol);
    g.drawEllipse(cursorPt.x - 11.0f, cursorPt.y - 11.0f, 22.0f, 22.0f, 1.8f);
    g.drawLine(cursorPt.x - 16.5f, cursorPt.y, cursorPt.x - 4.0f, cursorPt.y, 1.5f);
    g.drawLine(cursorPt.x + 4.0f, cursorPt.y, cursorPt.x + 16.5f, cursorPt.y, 1.5f);
    g.drawLine(cursorPt.x, cursorPt.y - 16.5f, cursorPt.x, cursorPt.y - 4.0f, 1.5f);
    g.drawLine(cursorPt.x, cursorPt.y + 4.0f, cursorPt.x, cursorPt.y + 16.5f, 1.5f);
    g.setColour(juce::Colour(ModernAnalogPalette::textPrimary));
    g.fillEllipse(cursorPt.x - 2.3f, cursorPt.y - 2.3f, 4.6f, 4.6f);

    // 4. Live Blend Recipe Footer
    juce::String recipe;
    for (int k = 0; k < blendCount; ++k) {
        const auto& c = top4[static_cast<std::size_t>(k)];
        if (const auto* m = engine_.getModel(c.modelIndex)) {
            if (recipe.isNotEmpty()) recipe += "   +   ";
            recipe += juce::String(m->name) + " " + juce::String(static_cast<int>(std::lround(c.weight * 100.0f))) + "%";
        }
    }
    const auto footer = outer.reduced(12.0f, 5.0f).removeFromBottom(16.0f);
    g.setFont(juce::FontOptions(10.2f, juce::Font::bold));
    g.setColour(juce::Colour(ModernAnalogPalette::accentBright));
    g.drawText("ACTIVE BLEND:  " + recipe, footer, juce::Justification::centredLeft, true);
}

void PickupMapComponent::updateFromMouse(juce::Point<float> pos, bool allowSnapToIcon) {
    const auto field = getFieldBounds();
    float nx = std::clamp((pos.x - field.getX()) / std::max(1.0f, field.getWidth()), 0.0f, 1.0f);
    float ny = std::clamp((field.getBottom() - pos.y) / std::max(1.0f, field.getHeight()), 0.0f, 1.0f);

    if (allowSnapToIcon) {
        const int nModels = engine_.getNumModels();
        for (int i = 0; i < nModels; ++i) {
            if (const auto* m = engine_.getModel(i); m != nullptr && m->showOnMap) {
                const auto pt = normToScreen(m->mapX, m->mapY);
                if (pt.getDistanceFrom(pos) <= 18.0f) {
                    nx = m->mapX;
                    ny = m->mapY;
                    break;
                }
            }
        }
    }

    normX_ = nx;
    normY_ = ny;
    if (paramX_ != nullptr) paramX_->setValueNotifyingHost(normX_);
    if (paramY_ != nullptr) paramY_->setValueNotifyingHost(normY_);
    if (onMapTouched) {
        onMapTouched();
    }
    repaint();
}

void PickupMapComponent::mouseDown(const juce::MouseEvent& e) {
    dragging_ = true;
    if (paramX_ != nullptr) paramX_->beginChangeGesture();
    if (paramY_ != nullptr) paramY_->beginChangeGesture();
    updateFromMouse(e.position, true);
}

void PickupMapComponent::mouseDrag(const juce::MouseEvent& e) {
    if (dragging_) {
        updateFromMouse(e.position, false);
    }
}

void PickupMapComponent::mouseUp(const juce::MouseEvent&) {
    if (dragging_) {
        dragging_ = false;
        if (paramX_ != nullptr) paramX_->endChangeGesture();
        if (paramY_ != nullptr) paramY_->endChangeGesture();
    }
}

void PickupMapComponent::timerCallback() {
    if (dragging_) {
        return;
    }
    const float px = (paramX_ != nullptr) ? paramX_->getValue() : normX_;
    const float py = (paramY_ != nullptr) ? paramY_->getValue() : normY_;
    if (std::abs(px - normX_) > 1e-3f || std::abs(py - normY_) > 1e-3f) {
        normX_ = px;
        normY_ = py;
        repaint();
    }
}

} // namespace openpickup

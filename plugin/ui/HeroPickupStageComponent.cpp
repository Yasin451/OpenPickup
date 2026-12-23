#include "plugin/ui/HeroPickupStageComponent.h"
#include "plugin/ui/OpenPickupLookAndFeel.h"

#include <cmath>
#include <numbers>

namespace openpickup {

void HeroPickupStageComponent::setPickupInfo(const juce::String& modelId,
                                             const juce::String& displayName,
                                             const juce::String& specBadge,
                                             const juce::String& familyBadge) {
    if (modelId_ != modelId || displayName_ != displayName || specBadge_ != specBadge || familyBadge_ != familyBadge) {
        modelId_ = modelId;
        displayName_ = displayName;
        specBadge_ = specBadge;
        familyBadge_ = familyBadge;
        repaint();
    }
}

void HeroPickupStageComponent::drawScrew(juce::Graphics& g, float cx, float cy, float r, float angleRad) const {
    g.setColour(juce::Colours::black.withAlpha(0.58f));
    g.fillEllipse(cx - r - 0.8f, cy - r - 0.5f, (r + 0.8f) * 2.0f, (r + 0.8f) * 2.0f);

    juce::ColourGradient steel(juce::Colour(0xfff1f5f9), cx - r * 0.65f, cy - r * 0.65f,
                               juce::Colour(0xff475569), cx + r * 0.75f, cy + r * 0.75f, false);
    g.setGradientFill(steel);
    g.fillEllipse(cx - r, cy - r, r * 2.0f, r * 2.0f);

    const float dx = std::cos(angleRad) * r * 0.74f;
    const float dy = std::sin(angleRad) * r * 0.74f;
    g.setColour(juce::Colour(0xff14181f));
    g.drawLine(cx - dx, cy - dy, cx + dx, cy + dy, juce::jmax(1.2f, r * 0.25f));
}

void HeroPickupStageComponent::drawFlameMapleBackground(juce::Graphics& g,
                                                        juce::Rectangle<float> area,
                                                        bool acousticSpruce) const {
    g.saveState();
    juce::Path clip;
    clip.addRoundedRectangle(area, 8.0f);
    g.reduceClipRegion(clip);

    if (acousticSpruce) {
        // Satin Smoked Natural Sitka Spruce acoustic top with deep vignette
        juce::ColourGradient spruce(juce::Colour(0xffd2b68a),
                                    area.getCentreX(), area.getCentreY(),
                                    juce::Colour(0xff382716),
                                    area.getRight() + 36.0f, area.getBottom() + 36.0f, true);
        spruce.addColour(0.55, juce::Colour(0xffa68556));
        g.setGradientFill(spruce);
        g.fillRect(area);

        for (int i = 0; i < 64; ++i) {
            const float y = area.getY() + (static_cast<float>(i) / 64.0f) * area.getHeight();
            g.setColour(juce::Colour(0xff4f3518).withAlpha(0.08f + 0.04f * std::sin(static_cast<float>(i) * 1.1f)));
            g.drawHorizontalLine(static_cast<int>(y), area.getX(), area.getRight());
        }
    } else {
        // Signature Smoked Charcoal Flame-Maple Custom-Shop Burst (cool slate-pewter center -> deep obsidian burst)
        juce::ColourGradient burst(juce::Colour(0xff46525e),
                                   area.getCentreX(), area.getCentreY(),
                                   juce::Colour(0xff0b0e13),
                                   area.getRight() + 32.0f, area.getBottom() + 28.0f, true);
        burst.addColour(0.36, juce::Colour(0xff2c3640));
        burst.addColour(0.72, juce::Colour(0xff151b22));
        g.setGradientFill(burst);
        g.fillRect(area);

        // Smooth organic tiger-stripe figured Flame-Maple chatoyance (soft sinusoidal luminance waves)
        const int numCols = 96;
        const float colW = area.getWidth() / static_cast<float>(numCols);
        for (int i = 0; i < numCols; ++i) {
            const float fx = static_cast<float>(i) / static_cast<float>(numCols);
            const float x = area.getX() + static_cast<float>(i) * colW;
            const float flameWave = 0.5f + 0.5f * std::sin(fx * 2.0f * std::numbers::pi_v<float> * 13.5f
                                                           + 0.45f * std::sin(fx * 19.0f));
            const float sheen = std::pow(flameWave, 1.8f);
            g.setColour(juce::Colour(0xff94b0c4).withAlpha(0.065f * sheen));
            g.fillRect(x, area.getY(), colW + 0.6f, area.getHeight());
            g.setColour(juce::Colours::black.withAlpha(0.11f * (1.0f - flameWave)));
            g.fillRect(x, area.getY(), colW + 0.6f, area.getHeight());
        }

        // Subtle curved organic wood-grain fibers running horizontally along the guitar top
        for (int i = 0; i < 40; ++i) {
            const float frac = static_cast<float>(i) / 40.0f;
            const float y = area.getY() + frac * area.getHeight();
            juce::Path fiber;
            fiber.startNewSubPath(area.getX(), y);
            const float w1 = 6.0f * std::sin(frac * 8.0f + 0.5f);
            fiber.cubicTo(area.getX() + area.getWidth() * 0.35f, y + w1,
                          area.getX() + area.getWidth() * 0.68f, y - w1 * 0.8f,
                          area.getRight(), y + w1 * 0.3f);
            g.setColour(juce::Colours::black.withAlpha(0.10f));
            g.strokePath(fiber, juce::PathStrokeType(1.1f));
        }

        // Subtle cool emerald studio edge ambient reflection
        juce::ColourGradient edgeGlow(juce::Colour(ModernAnalogPalette::accentMid).withAlpha(0.11f),
                                      area.getCentreX(), area.getY(),
                                      juce::Colours::transparentBlack,
                                      area.getCentreX(), area.getCentreY(), false);
        g.setGradientFill(edgeGlow);
        g.fillRect(area.withHeight(area.getHeight() * 0.5f));
    }

    // Studio overhead specular highlight & deep edge vignette
    juce::ColourGradient topShadow(juce::Colours::black.withAlpha(0.55f), area.getX(), area.getY(),
                                   juce::Colours::transparentBlack, area.getX(), area.getY() + 30.0f, false);
    g.setGradientFill(topShadow);
    g.fillRect(area.withHeight(32.0f));

    juce::ColourGradient botShadow(juce::Colours::transparentBlack, area.getX(), area.getBottom() - 32.0f,
                                   juce::Colours::black.withAlpha(0.65f), area.getX(), area.getBottom(), false);
    g.setGradientFill(botShadow);
    g.fillRect(area.withTrimmedTop(area.getHeight() - 34.0f));

    g.restoreState();
}

void HeroPickupStageComponent::drawStringsOverStage(juce::Graphics& g,
                                                    juce::Rectangle<float> area,
                                                    float pickupCenterY,
                                                    float pickupHeight,
                                                    bool bronzeAcoustic) const {
    g.saveState();
    juce::Path clip;
    clip.addRoundedRectangle(area, 8.0f);
    g.reduceClipRegion(clip);

    // Align all 6 horizontal guitar strings directly over the 6 vertical pole pieces!
    const float topY = pickupCenterY - pickupHeight * 0.385f;
    const float spanY = pickupHeight * 0.77f;

    for (int s = 0; s < 6; ++s) {
        const float frac = static_cast<float>(s) / 5.0f;
        const float y = topY + frac * spanY;
        const float thickness = 0.85f + frac * 1.45f; // High E (top) -> Low E wound (bottom)

        // Realistic soft drop shadow cast onto flame maple top & pickup below string
        g.setColour(juce::Colours::black.withAlpha(0.46f));
        g.drawLine(area.getX(), y + 3.6f, area.getRight(), y + 3.6f, thickness + 0.5f);

        const auto stringCol = bronzeAcoustic
                                   ? (s >= 2 ? juce::Colour(0xffdcb072) : juce::Colour(0xffe5e0d5))
                                   : (s >= 3 ? juce::Colour(0xffcbd5e1) : juce::Colour(0xffeef4f8));
        g.setColour(stringCol.withAlpha(0.86f));
        g.drawLine(area.getX(), y, area.getRight(), y, thickness);

        // Fine nickel/steel glint on upper edge of wire
        g.setColour(juce::Colours::white.withAlpha(0.48f));
        g.drawLine(area.getX(), y - thickness * 0.28f, area.getRight(), y - thickness * 0.28f, 0.55f);
    }

    g.restoreState();
}

void HeroPickupStageComponent::drawHeroPickup(juce::Graphics& g, juce::Rectangle<float> stage) const {
    const auto id = modelId_.toLowerCase();
    const float cx = stage.getCentreX();
    const float cy = stage.getCentreY();
    const float puH = juce::jlimit(175.0f, 232.0f, stage.getHeight() * 0.78f);

    // --- 1. Acoustic Soundhole / Studio Mic / Piezo Bridge ---
    if (id.contains("acoustic") && !id.contains("piezo")) {
        const float holeR = juce::jmin(stage.getWidth(), stage.getHeight()) * 0.30f;
        const float holeCx = cx - 22.0f;
        g.setColour(juce::Colour(0xff23160c));
        g.drawEllipse(holeCx - holeR - 11.0f, cy - holeR - 11.0f, (holeR + 11.0f) * 2.0f, (holeR + 11.0f) * 2.0f, 3.0f);
        g.setColour(juce::Colour(ModernAnalogPalette::accentBright).withAlpha(0.55f));
        g.drawEllipse(holeCx - holeR - 6.5f, cy - holeR - 6.5f, (holeR + 6.5f) * 2.0f, (holeR + 6.5f) * 2.0f, 1.8f);
        g.setColour(juce::Colour(0xffeae0cc).withAlpha(0.82f));
        g.drawEllipse(holeCx - holeR - 3.0f, cy - holeR - 3.0f, (holeR + 3.0f) * 2.0f, (holeR + 3.0f) * 2.0f, 1.6f);

        juce::ColourGradient cavity(juce::Colour(0xff2a190d), holeCx + holeR * 0.25f, cy + holeR * 0.2f,
                                    juce::Colour(0xff080402), holeCx - holeR * 0.6f, cy - holeR * 0.6f, true);
        g.setGradientFill(cavity);
        g.fillEllipse(holeCx - holeR, cy - holeR, holeR * 2.0f, holeR * 2.0f);

        // Ebony acoustic bridge on right side of soundhole
        const juce::Rectangle<float> bridge(stage.getRight() - 62.0f, cy - puH * 0.46f, 32.0f, puH * 0.92f);
        g.setColour(juce::Colours::black.withAlpha(0.50f));
        g.fillRoundedRectangle(bridge.translated(3.0f, 4.0f), 7.0f);
        g.setColour(juce::Colour(0xff1a1410));
        g.fillRoundedRectangle(bridge, 7.0f);
        g.setColour(juce::Colour(0xfff1eadc));
        g.fillRoundedRectangle(bridge.getX() + 7.0f, bridge.getY() + 14.0f, 4.5f, bridge.getHeight() - 28.0f, 2.0f);

        if (id.contains("studio")) {
            const juce::Rectangle<float> mic(holeCx - holeR - 44.0f, cy + 16.0f, 20.0f, 58.0f);
            g.setColour(juce::Colours::black.withAlpha(0.45f));
            g.fillRoundedRectangle(mic.translated(3.0f, 4.0f), 10.0f);
            juce::ColourGradient mg(juce::Colour(0xff5a6778), mic.getX(), mic.getY(),
                                    juce::Colour(0xff1c222b), mic.getRight(), mic.getBottom(), false);
            g.setGradientFill(mg);
            g.fillRoundedRectangle(mic, 10.0f);
            g.setColour(juce::Colour(ModernAnalogPalette::accentBright).withAlpha(0.8f));
            g.drawRoundedRectangle(mic.withHeight(22.0f), 10.0f, 1.2f);
        }
        return;
    }

    if (id.contains("piezo")) {
        const float bw = 54.0f;
        const juce::Rectangle<float> bridge(cx - bw * 0.5f, cy - puH * 0.5f, bw, puH);
        g.setColour(juce::Colours::black.withAlpha(0.55f));
        g.fillRoundedRectangle(bridge.translated(4.0f, 6.0f), 10.0f);
        juce::ColourGradient eb(juce::Colour(0xff2c333d), bridge.getX(), bridge.getY(),
                                juce::Colour(0xff0f1217), bridge.getRight(), bridge.getBottom(), false);
        g.setGradientFill(eb);
        g.fillRoundedRectangle(bridge, 10.0f);
        g.setColour(juce::Colour(ModernAnalogPalette::borderBright));
        g.drawRoundedRectangle(bridge, 10.0f, 1.2f);

        const juce::Rectangle<float> saddle(bridge.getX() + 12.0f, bridge.getY() + 18.0f, 8.0f, puH - 36.0f);
        g.setColour(juce::Colour(ModernAnalogPalette::accentBright));
        g.fillRoundedRectangle(saddle, 3.5f);

        const float poleTop = cy - puH * 0.385f;
        const float poleSpan = puH * 0.77f;
        for (int i = 0; i < 6; ++i) {
            const float py = poleTop + (static_cast<float>(i) / 5.0f) * poleSpan;
            const float px = bridge.getRight() - 15.0f;
            g.setColour(juce::Colour(0xff0a0c10));
            g.fillEllipse(px - 6.0f, py - 6.0f, 12.0f, 12.0f);
            g.setColour(juce::Colour(0xffeef4f8));
            g.fillEllipse(px - 2.3f, py - 2.3f, 4.6f, 4.6f);
        }
        return;
    }

    // --- 2. Humbucker Hero Close-Ups (All 9 Varieties) ---
    if (id.contains("hb_")) {
        const float puW = 104.0f;
        const juce::Rectangle<float> body(cx - puW * 0.5f, cy - puH * 0.5f, puW, puH);

        // Anodized titanium mounting ring frame around pickup
        const auto ring = body.expanded(13.0f, 12.0f);
        g.setColour(juce::Colours::black.withAlpha(0.60f));
        g.fillRoundedRectangle(ring.translated(4.0f, 6.0f), 8.0f);
        juce::ColourGradient ringGrad(juce::Colour(0xff232a34), ring.getX(), ring.getY(),
                                      juce::Colour(0xff0e1217), ring.getRight(), ring.getBottom(), false);
        g.setGradientFill(ringGrad);
        g.fillRoundedRectangle(ring, 8.0f);
        g.setColour(juce::Colour(ModernAnalogPalette::borderBright).withAlpha(0.65f));
        g.drawRoundedRectangle(ring, 8.0f, 1.0f);

        // 4 ring corner screws + 2 pickup height screws
        const float ci = 6.5f;
        drawScrew(g, ring.getX() + ci, ring.getY() + ci, 3.2f, 0.4f);
        drawScrew(g, ring.getRight() - ci, ring.getY() + ci, 3.2f, 1.3f);
        drawScrew(g, ring.getX() + ci, ring.getBottom() - ci, 3.2f, 2.2f);
        drawScrew(g, ring.getRight() - ci, ring.getBottom() - ci, 3.2f, 0.9f);
        drawScrew(g, cx, ring.getY() + 6.0f, 3.8f, 0.5f);
        drawScrew(g, cx, ring.getBottom() - 6.0f, 3.8f, 1.9f);

        const float leftX = body.getX() + puW * 0.27f;
        const float rightX = body.getRight() - puW * 0.27f;
        const float poleTop = cy - puH * 0.385f;
        const float poleSpan = puH * 0.77f;

        if (id.contains("paf") || id.contains("jazz") || id.contains("wide")) {
            const bool isGold = id.contains("jazz");
            juce::ColourGradient metal(isGold ? juce::Colour(0xffe8d29d) : juce::Colour(0xffe8eef5),
                                       body.getX(), body.getY(),
                                       isGold ? juce::Colour(0xff725828) : juce::Colour(0xff525f6f),
                                       body.getRight(), body.getBottom(), false);
            metal.addColour(0.45, isGold ? juce::Colour(0xffc9ae6f) : juce::Colour(0xffc0cbd8));
            g.setGradientFill(metal);
            g.fillRoundedRectangle(body, 10.0f);
            g.setColour(juce::Colours::white.withAlpha(0.32f));
            g.drawRoundedRectangle(body.reduced(1.4f), 9.0f, 1.1f);
            g.setColour(juce::Colours::black.withAlpha(0.65f));
            g.drawRoundedRectangle(body, 10.0f, 1.4f);

            if (id.contains("wide")) {
                for (int i = 0; i < 6; ++i) {
                    const float py = poleTop + (static_cast<float>(i) / 5.0f) * poleSpan;
                    const float px = (i < 3) ? leftX : rightX;
                    drawScrew(g, px, py, 6.0f, 0.35f + 0.45f * static_cast<float>(i));
                }
            } else {
                for (int i = 0; i < 6; ++i) {
                    const float py = poleTop + (static_cast<float>(i) / 5.0f) * poleSpan;
                    drawScrew(g, leftX, py, 5.8f, 0.25f + 0.5f * static_cast<float>(i));
                    if (id.contains("paf")) {
                        g.setColour(juce::Colours::black.withAlpha(0.14f));
                        g.fillEllipse(rightX - 4.4f, py - 4.4f, 8.8f, 8.8f);
                    }
                }
            }
            return;
        }

        if (id.contains("active")) {
            juce::ColourGradient matte(juce::Colour(0xff29313b), body.getX(), body.getY(),
                                       juce::Colour(0xff0d1116), body.getRight(), body.getBottom(), false);
            g.setGradientFill(matte);
            g.fillRoundedRectangle(body, 8.0f);
            g.setColour(juce::Colour(ModernAnalogPalette::accentMid).withAlpha(0.55f));
            g.drawRoundedRectangle(body.reduced(1.5f), 7.5f, 1.1f);
            g.setColour(juce::Colour(ModernAnalogPalette::accentBright));
            g.setFont(juce::FontOptions(10.5f, juce::Font::bold));
            g.drawText("OP-ACT", body.reduced(8.0f, 10.0f).removeFromBottom(16.0f), juce::Justification::centredRight);
            return;
        }

        if (id.contains("rails")) {
            g.setColour(juce::Colour(0xff12161c));
            g.fillRoundedRectangle(body, 11.0f);
            g.setColour(juce::Colour(ModernAnalogPalette::borderBright));
            g.drawRoundedRectangle(body, 11.0f, 1.2f);
            for (float rx : { leftX, rightX }) {
                const juce::Rectangle<float> blade(rx - 5.5f, body.getY() + 14.0f, 11.0f, puH - 28.0f);
                juce::ColourGradient chrome(juce::Colour(0xfff4f8fc), blade.getX(), blade.getY(),
                                            juce::Colour(0xff526070), blade.getRight(), blade.getY(), false);
                chrome.addColour(0.42, juce::Colour(0xffcfd8e3));
                g.setGradientFill(chrome);
                g.fillRoundedRectangle(blade, 4.5f);
                g.setColour(juce::Colours::black.withAlpha(0.55f));
                g.drawRoundedRectangle(blade, 4.5f, 1.0f);
            }
            return;
        }

        if (id.contains("bright") || id.contains("filter")) {
            juce::ColourGradient chrome(juce::Colour(0xfff2f6fa), body.getX(), body.getY(),
                                        juce::Colour(0xff5c6a7a), body.getRight(), body.getBottom(), false);
            g.setGradientFill(chrome);
            g.fillRoundedRectangle(body, 10.0f);
            g.setColour(juce::Colour(0xff202730));
            g.drawRoundedRectangle(body, 10.0f, 1.4f);
            for (float sx : { leftX, rightX }) {
                const juce::Rectangle<float> slot(sx - 12.0f, body.getY() + 12.0f, 24.0f, puH - 24.0f);
                g.setColour(juce::Colour(0xff141920));
                g.fillRoundedRectangle(slot, 6.0f);
                for (int i = 0; i < 6; ++i) {
                    const float py = poleTop + (static_cast<float>(i) / 5.0f) * poleSpan;
                    drawScrew(g, sx, py, 5.0f, 0.7f);
                }
            }
            return;
        }

        // Open Dual-Bobbin Humbuckers (Modern Zebra Black+Platinum-Cream / Classic Double-Black / Split Hybrid)
        const bool isZebra = id.contains("modern");
        const bool isSplit = id.contains("split");

        const auto leftBob = body.withWidth(puW * 0.49f).reduced(1.5f, 2.0f);
        const auto rightBob = body.withLeft(body.getRight() - puW * 0.49f).reduced(1.5f, 2.0f);
        const float br = leftBob.getWidth() * 0.44f;

        juce::ColourGradient blackBob(juce::Colour(0xff2e3640), leftBob.getX(), leftBob.getY(),
                                      juce::Colour(0xff0d1015), leftBob.getRight(), leftBob.getBottom(), false);
        g.setGradientFill(blackBob);
        g.fillRoundedRectangle(leftBob, br);
        g.setColour(juce::Colours::white.withAlpha(0.14f));
        g.drawRoundedRectangle(leftBob.reduced(0.8f), br - 0.8f, 1.0f);

        if (isZebra) {
            juce::ColourGradient creamBob(juce::Colour(0xfff5efe0), rightBob.getX(), rightBob.getY(),
                                          juce::Colour(0xffcec4ad), rightBob.getRight(), rightBob.getBottom(), false);
            g.setGradientFill(creamBob);
            g.fillRoundedRectangle(rightBob, br);
            g.setColour(juce::Colours::black.withAlpha(0.38f));
            g.drawRoundedRectangle(rightBob, br, 1.1f);
        } else {
            juce::ColourGradient rBob(juce::Colour(isSplit ? 0xff192028 : 0xff2b333d), rightBob.getX(), rightBob.getY(),
                                      juce::Colour(0xff0b0e13), rightBob.getRight(), rightBob.getBottom(), false);
            g.setGradientFill(rBob);
            g.fillRoundedRectangle(rightBob, br);
            g.setColour(juce::Colours::white.withAlpha(isSplit ? 0.06f : 0.14f));
            g.drawRoundedRectangle(rightBob.reduced(0.8f), br - 0.8f, 1.0f);
        }

        for (int i = 0; i < 6; ++i) {
            const float py = poleTop + (static_cast<float>(i) / 5.0f) * poleSpan;
            drawScrew(g, leftBob.getCentreX(), py, 6.0f, 0.3f + 0.4f * static_cast<float>(i));
            const float rx = rightBob.getCentreX();
            const float sr = 5.8f;
            juce::ColourGradient slug(juce::Colour(isSplit ? 0xff708090 : 0xffe2eaf2), rx - sr, py - sr,
                                      juce::Colour(isSplit ? 0xff28313b : 0xff525f6e), rx + sr, py + sr, false);
            g.setGradientFill(slug);
            g.fillEllipse(rx - sr, py - sr, sr * 2.0f, sr * 2.0f);
            g.setColour(juce::Colours::black.withAlpha(0.45f));
            g.drawEllipse(rx - sr, py - sr, sr * 2.0f, sr * 2.0f, 0.9f);
        }
        return;
    }

    // --- 3. P90 Soapbar Hero Close-Up ---
    if (id.contains("p90")) {
        const float pw = 74.0f;
        const juce::Rectangle<float> soap(cx - pw * 0.5f, cy - puH * 0.5f, pw, puH);
        g.setColour(juce::Colours::black.withAlpha(0.60f));
        g.fillRoundedRectangle(soap.translated(4.5f, 6.5f), 13.0f);

        juce::ColourGradient cream(juce::Colour(0xfff5efe0), soap.getX(), soap.getY(),
                                   juce::Colour(0xffccc2ab), soap.getRight(), soap.getBottom(), false);
        g.setGradientFill(cream);
        g.fillRoundedRectangle(soap, 13.0f);
        g.setColour(juce::Colours::white.withAlpha(0.45f));
        g.drawRoundedRectangle(soap.reduced(1.5f), 12.0f, 1.2f);
        g.setColour(juce::Colours::black.withAlpha(0.50f));
        g.drawRoundedRectangle(soap, 13.0f, 1.3f);

        const float poleTop = cy - puH * 0.385f;
        const float poleSpan = puH * 0.77f;
        for (int i = 0; i < 6; ++i) {
            const float py = poleTop + (static_cast<float>(i) / 5.0f) * poleSpan;
            drawScrew(g, cx, py, 6.2f, 0.4f + 0.5f * static_cast<float>(i));
        }
        return;
    }

    // --- 4. Single-Coil Hero Close-Ups (All 8 Varieties) ---
    auto drawSingleUnit = [&](float ox, float angleRad, int variant) {
        g.saveState();
        if (std::abs(angleRad) > 1e-4f) {
            g.addTransform(juce::AffineTransform::rotation(angleRad, ox, cy));
        }

        const float sw = (variant == 4) ? 52.0f : (variant == 5 ? 44.0f : 54.0f);
        const juce::Rectangle<float> box(ox - sw * 0.5f, cy - puH * 0.5f, sw, puH);
        const float r = sw * 0.48f;

        if (variant == 4) {
            const auto plate = box.expanded(18.0f, 8.0f);
            g.setColour(juce::Colours::black.withAlpha(0.58f));
            g.fillRoundedRectangle(plate.translated(4.5f, 6.0f), 10.0f);
            juce::ColourGradient steel(juce::Colour(0xffe8eef5), plate.getX(), plate.getY(),
                                       juce::Colour(0xff5b6978), plate.getRight(), plate.getBottom(), false);
            g.setGradientFill(steel);
            g.fillRoundedRectangle(plate, 10.0f);
            g.setColour(juce::Colours::black.withAlpha(0.55f));
            g.drawRoundedRectangle(plate, 10.0f, 1.3f);
            drawScrew(g, plate.getX() + 9.0f, plate.getCentreY(), 4.0f, 0.4f);
            drawScrew(g, plate.getRight() - 9.0f, plate.getY() + 14.0f, 4.0f, 1.7f);
            drawScrew(g, plate.getRight() - 9.0f, plate.getBottom() - 14.0f, 4.0f, 2.5f);
        }

        g.setColour(juce::Colours::black.withAlpha(0.60f));
        g.fillRoundedRectangle(box.translated(4.0f, 6.0f), r);

        if (variant == 3) {
            // Active Single-Coil: Dark machined titanium base + satin pearl cover + emerald micro-badge
            g.setColour(juce::Colour(0xff10141a));
            g.fillRoundedRectangle(box.expanded(3.0f, 2.0f), r + 2.0f);
            const auto cover = box.reduced(3.5f, 14.0f);
            juce::ColourGradient white(juce::Colour(0xfff6f9fc), cover.getX(), cover.getY(),
                                       juce::Colour(0xffcbd5e1), cover.getRight(), cover.getBottom(), false);
            g.setGradientFill(white);
            g.fillRoundedRectangle(cover, cover.getWidth() * 0.46f);
            drawScrew(g, ox, box.getY() + 7.5f, 3.5f, 0.5f);
            drawScrew(g, ox, box.getBottom() - 7.5f, 3.5f, 1.5f);
            g.setColour(juce::Colour(ModernAnalogPalette::accentDark));
            g.setFont(juce::FontOptions(9.2f, juce::Font::bold));
            g.drawText("OP-S", cover.reduced(4.0f, 12.0f).removeFromBottom(14.0f), juce::Justification::centred);
            g.restoreState();
            return;
        }

        if (variant == 5) {
            juce::ColourGradient chrome(juce::Colour(0xfff4f8fc), box.getX(), box.getY(),
                                        juce::Colour(0xff526070), box.getRight(), box.getY(), false);
            chrome.addColour(0.45, juce::Colour(0xffd0dae6));
            g.setGradientFill(chrome);
            g.fillRoundedRectangle(box, r);
            g.setColour(juce::Colours::black.withAlpha(0.55f));
            g.drawRoundedRectangle(box, r, 1.3f);
            g.restoreState();
            return;
        }

        juce::Colour cTop(0xfff4efe2), cBot(0xffcdc4af);
        if (variant == 1 || variant == 4) {
            cTop = juce::Colour(0xff2b3440);
            cBot = juce::Colour(0xff0e1217);
        } else if (variant == 2) {
            cTop = juce::Colour(0xfff4f7fa);
            cBot = juce::Colour(0xffcad4e0);
        }
        juce::ColourGradient cov(cTop, box.getX(), box.getY(), cBot, box.getRight(), box.getBottom(), false);
        g.setGradientFill(cov);
        g.fillRoundedRectangle(box, r);
        g.setColour(juce::Colours::white.withAlpha(variant == 1 || variant == 4 ? 0.14f : 0.48f));
        g.drawRoundedRectangle(box.reduced(1.2f), r - 1.2f, 1.1f);
        g.setColour(juce::Colours::black.withAlpha(0.50f));
        g.drawRoundedRectangle(box, r, 1.3f);

        if (variant != 4) {
            drawScrew(g, ox, box.getY() + 10.5f, 3.6f, 0.4f);
            drawScrew(g, ox, box.getBottom() - 10.5f, 3.6f, 1.6f);
        }

        const float poleTop = cy - puH * 0.385f;
        const float poleSpan = puH * 0.77f;
        const float pr = 6.2f;
        for (int i = 0; i < 6; ++i) {
            const float py = poleTop + (static_cast<float>(i) / 5.0f) * poleSpan;
            g.setColour(juce::Colours::black.withAlpha(0.45f));
            g.fillEllipse(ox - pr - 0.8f, py - pr - 0.5f, (pr + 0.8f) * 2.0f, (pr + 0.8f) * 2.0f);
            juce::ColourGradient pole(juce::Colour(0xffeef4fa), ox - pr, py - pr,
                                      juce::Colour(0xff4e5c6b), ox + pr, py + pr, false);
            g.setGradientFill(pole);
            g.fillEllipse(ox - pr, py - pr, pr * 2.0f, pr * 2.0f);
        }
        g.restoreState();
    };

    if (id.contains("bridge_mid") || id.contains("pos2")) {
        drawSingleUnit(cx - 38.0f, -0.14f, 0);
        drawSingleUnit(cx + 38.0f, 0.0f, 0);
    } else if (id.contains("neck_mid") || id.contains("pos4")) {
        drawSingleUnit(cx - 36.0f, 0.0f, 0);
        drawSingleUnit(cx + 36.0f, 0.0f, 0);
    } else if (id.contains("twang_bridge")) {
        drawSingleUnit(cx, -0.12f, 4);
    } else if (id.contains("twang_neck")) {
        drawSingleUnit(cx, 0.0f, 5);
    } else if (id.contains("active")) {
        // S-Bridge Bite: classic slanted S-Style Alnico V bridge single-coil (black vintage cover)
        drawSingleUnit(cx, -0.13f, 1);
    } else if (id.contains("hot")) {
        // S-Middle Woody: classic upright parchment middle single-coil
        drawSingleUnit(cx, 0.0f, 2);
    } else if (id.contains("modern")) {
        // '54 S-Neck Bell: vintage crisp white '54 Alnico single-coil
        drawSingleUnit(cx, 0.0f, 2);
    } else {
        // '62 S-Neck Glass: aged vintage cream Alnico V neck single-coil
        drawSingleUnit(cx, 0.0f, 0);
    }
}

void HeroPickupStageComponent::paint(juce::Graphics& g) {
    const auto bounds = getLocalBounds().toFloat().reduced(2.0f);
    const bool acousticSpruce = modelId_.contains("acoustic") && !modelId_.contains("piezo");

    drawFlameMapleBackground(g, bounds, acousticSpruce);

    const auto heroArea = bounds.reduced(12.0f, 36.0f);
    const float puH = juce::jlimit(175.0f, 232.0f, heroArea.getHeight() * 0.78f);

    drawHeroPickup(g, heroArea);
    drawStringsOverStage(g, bounds, heroArea.getCentreY(), puH, acousticSpruce || modelId_.contains("piezo"));

    // Sleek recessed translucent top info bar (Pickup Name + Family pill)
    const auto topPill = juce::Rectangle<float>(bounds.getX() + 10.0f, bounds.getY() + 8.0f,
                                                bounds.getWidth() - 20.0f, 26.0f);
    g.setColour(juce::Colour(ModernAnalogPalette::bgVoid).withAlpha(0.74f));
    g.fillRoundedRectangle(topPill, 6.0f);
    g.setColour(juce::Colour(ModernAnalogPalette::accentDark).withAlpha(0.85f));
    g.drawRoundedRectangle(topPill, 6.0f, 0.95f);

    g.setFont(juce::FontOptions(11.8f, juce::Font::bold));
    g.setColour(juce::Colour(ModernAnalogPalette::textPrimary));
    g.drawText(displayName_, topPill.reduced(10.0f, 0.0f), juce::Justification::centredLeft, true);

    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.setColour(juce::Colour(ModernAnalogPalette::accentBright));
    g.drawText(familyBadge_, topPill.reduced(10.0f, 0.0f), juce::Justification::centredRight, true);

    // Bottom translucent live RLC spec strip
    const auto botPill = juce::Rectangle<float>(bounds.getX() + 10.0f, bounds.getBottom() - 30.0f,
                                                bounds.getWidth() - 20.0f, 22.0f);
    g.setColour(juce::Colour(ModernAnalogPalette::bgVoid).withAlpha(0.72f));
    g.fillRoundedRectangle(botPill, 5.0f);
    g.setColour(juce::Colour(ModernAnalogPalette::borderSubtle));
    g.drawRoundedRectangle(botPill, 5.0f, 0.85f);

    g.setFont(juce::FontOptions(9.8f, juce::Font::bold));
    g.setColour(juce::Colour(ModernAnalogPalette::platinumIce));
    g.drawText(specBadge_, botPill.reduced(10.0f, 0.0f), juce::Justification::centred, true);

    // Outer satin frame border
    g.setColour(juce::Colour(ModernAnalogPalette::borderBright).withAlpha(0.70f));
    g.drawRoundedRectangle(bounds, 8.0f, 1.2f);
}

} // namespace openpickup

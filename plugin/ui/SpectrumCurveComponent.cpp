#include "plugin/ui/SpectrumCurveComponent.h"
#include "plugin/ui/OpenPickupLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace openpickup {

namespace {
constexpr float kMinFreq = 50.0f;
constexpr float kMaxFreq = 12000.0f;
constexpr float kMinDb = -21.0f;
constexpr float kMaxDb = 15.0f;

float freqToX(float freqHz, const juce::Rectangle<float>& plot) noexcept {
    const float logMin = std::log10(kMinFreq);
    const float logMax = std::log10(kMaxFreq);
    const float norm = (std::log10(std::clamp(freqHz, kMinFreq, kMaxFreq)) - logMin) / (logMax - logMin);
    return plot.getX() + norm * plot.getWidth();
}

float dbToY(float db, const juce::Rectangle<float>& plot) noexcept {
    const float norm = (std::clamp(db, kMinDb, kMaxDb) - kMinDb) / (kMaxDb - kMinDb);
    return plot.getBottom() - norm * plot.getHeight();
}
} // namespace

SpectrumCurveComponent::SpectrumCurveComponent(const OpenPickupEngine& engine)
    : engine_(engine) {
    smoothedOutSpecDb_.fill(-80.0f);
    smoothedInSpecDb_.fill(-80.0f);
    startTimerHz(30);
}

SpectrumCurveComponent::~SpectrumCurveComponent() {
    stopTimer();
}

void SpectrumCurveComponent::computeLiveSpectrum() {
    engine_.copyScopeBuffers(scopeIn_, scopeOut_);

    auto runFft = [&](const std::array<float, kFftSize>& src, std::array<float, kFftSize / 2>& smoothed) {
        std::fill(fftBuf_.begin(), fftBuf_.end(), 0.0f);
        std::copy(src.begin(), src.end(), fftBuf_.begin());
        window_.multiplyWithWindowingTable(fftBuf_.data(), kFftSize);
        fft_.performFrequencyOnlyForwardTransform(fftBuf_.data());

        constexpr float normFactor = 2.0f / static_cast<float>(kFftSize);
        for (std::size_t i = 0; i < smoothed.size(); ++i) {
            const float mag = fftBuf_[i] * normFactor;
            const float db = 20.0f * std::log10(std::max(mag, 1e-5f));
            const float coeff = (db > smoothed[i]) ? 0.55f : 0.85f;
            smoothed[i] = coeff * smoothed[i] + (1.0f - coeff) * db;
        }
    };

    runFft(scopeIn_, smoothedInSpecDb_);
    runFft(scopeOut_, smoothedOutSpecDb_);
}

void SpectrumCurveComponent::timerCallback() {
    computeLiveSpectrum();
    repaint();
}

void SpectrumCurveComponent::paint(juce::Graphics& g) {
    const auto outer = getLocalBounds().toFloat().reduced(2.0f);
    ModernAnalogDraw::drawAnodizedPanel(g, outer, 7.0f, true);

    auto headerArea = outer.reduced(10.0f, 5.0f).removeFromTop(16.0f);
    g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
    g.setColour(juce::Colour(ModernAnalogPalette::textSecondary));
    g.drawText("FREQUENCY RESPONSE ANALYZER", headerArea, juce::Justification::centredLeft);

    auto legend = headerArea;
    g.setFont(juce::FontOptions(9.2f, juce::Font::bold));
    g.setColour(juce::Colour(ModernAnalogPalette::accentBright));
    g.drawText("Target", legend.removeFromRight(46.0f), juce::Justification::centredRight);
    g.setColour(juce::Colour(ModernAnalogPalette::warmAmber));
    g.drawText("Source EQ", legend.removeFromRight(62.0f), juce::Justification::centredRight);
    g.setColour(juce::Colour(ModernAnalogPalette::platinumIce));
    g.drawText("Live Out", legend.removeFromRight(54.0f), juce::Justification::centredRight);

    const auto screen = outer.withTrimmedTop(24.0f).reduced(6.0f, 6.0f);
    g.setColour(juce::Colour(ModernAnalogPalette::scopeBg));
    g.fillRoundedRectangle(screen, 5.0f);

    const auto plot = screen.reduced(32.0f, 12.0f).withTrimmedBottom(6.0f);

    const std::array<float, 8> gridFreqs{ 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 6000.0f, 10000.0f };
    const std::array<const char*, 8> freqLabels{ "100", "200", "500", "1k", "2k", "4k", "6k", "10k" };
    g.setFont(juce::FontOptions(9.0f));
    for (std::size_t i = 0; i < gridFreqs.size(); ++i) {
        const float x = freqToX(gridFreqs[i], plot);
        g.setColour(juce::Colour(ModernAnalogPalette::borderSubtle).withAlpha(0.50f));
        g.drawVerticalLine(static_cast<int>(x), plot.getY(), plot.getBottom());
        g.setColour(juce::Colour(ModernAnalogPalette::textMuted));
        g.drawText(freqLabels[i], static_cast<int>(x) - 16, static_cast<int>(plot.getBottom()) + 2, 32, 12,
                   juce::Justification::centred);
    }

    const std::array<float, 6> gridDbs{ -18.0f, -12.0f, -6.0f, 0.0f, 6.0f, 12.0f };
    for (float db : gridDbs) {
        const float y = dbToY(db, plot);
        g.setColour(juce::Colour(ModernAnalogPalette::borderSubtle).withAlpha(db == 0.0f ? 0.95f : 0.45f));
        g.drawHorizontalLine(static_cast<int>(y), plot.getX(), plot.getRight());
        g.setColour(juce::Colour(ModernAnalogPalette::textMuted));
        g.drawText(juce::String(static_cast<int>(db)) + "dB",
                   static_cast<int>(screen.getX()) + 2, static_cast<int>(y) - 6, 28, 12,
                   juce::Justification::centredRight);
    }

    g.saveState();
    juce::Path clip;
    clip.addRoundedRectangle(screen, 5.0f);
    g.reduceClipRegion(clip);

    // 1. Live Output FFT Spectrum (soft platinum-ice fill)
    {
        juce::Path specPath;
        bool started = false;
        const float binHz = static_cast<float>(sampleRate_) / static_cast<float>(kFftSize);
        for (std::size_t bin = 1; bin < smoothedOutSpecDb_.size(); ++bin) {
            const float f = static_cast<float>(bin) * binHz;
            if (f < kMinFreq || f > kMaxFreq) continue;
            const float x = freqToX(f, plot);
            const float norm = std::clamp((smoothedOutSpecDb_[bin] + 78.0f) / 68.0f, 0.0f, 1.0f);
            const float y = plot.getBottom() - norm * plot.getHeight();
            if (!started) {
                specPath.startNewSubPath(x, plot.getBottom());
                specPath.lineTo(x, y);
                started = true;
            } else {
                specPath.lineTo(x, y);
            }
        }
        if (started) {
            specPath.lineTo(plot.getRight(), plot.getBottom());
            specPath.closeSubPath();
            g.setColour(juce::Colour(ModernAnalogPalette::platinumIce).withAlpha(0.11f));
            g.fillPath(specPath);
            g.setColour(juce::Colour(ModernAnalogPalette::platinumIce).withAlpha(0.32f));
            g.strokePath(specPath, juce::PathStrokeType(1.0f));
        }
    }

    // 2. Source Neutralizer Curve (dashed warm amber)
    {
        juce::Path srcPath;
        constexpr int kPoints = 140;
        const float logMin = std::log10(kMinFreq);
        const float logMax = std::log10(kMaxFreq);
        for (int i = 0; i < kPoints; ++i) {
            const float frac = static_cast<float>(i) / static_cast<float>(kPoints - 1);
            const float f = std::pow(10.0f, logMin + frac * (logMax - logMin));
            const float db = static_cast<float>(engine_.getSourceNeutralizerDb(static_cast<double>(f)));
            const float x = plot.getX() + frac * plot.getWidth();
            const float y = dbToY(db, plot);
            if (i == 0) srcPath.startNewSubPath(x, y);
            else srcPath.lineTo(x, y);
        }
        juce::Path dashed;
        const float dashLens[2] = { 5.0f, 4.0f };
        juce::PathStrokeType(1.4f).createDashedStroke(dashed, srcPath, dashLens, 2);
        g.setColour(juce::Colour(ModernAnalogPalette::warmAmber).withAlpha(0.85f));
        g.fillPath(dashed);
    }

    // 3. Target Pickup Curve (luminous Midnight Emerald / Mint-Teal glow)
    {
        juce::Path tgtPath;
        juce::Path fillPath;
        constexpr int kPoints = 160;
        const float logMin = std::log10(kMinFreq);
        const float logMax = std::log10(kMaxFreq);
        const float zeroY = dbToY(0.0f, plot);
        for (int i = 0; i < kPoints; ++i) {
            const float frac = static_cast<float>(i) / static_cast<float>(kPoints - 1);
            const float f = std::pow(10.0f, logMin + frac * (logMax - logMin));
            const float db = static_cast<float>(engine_.getTargetPickupAndBodyDb(static_cast<double>(f)));
            const float x = plot.getX() + frac * plot.getWidth();
            const float y = dbToY(db, plot);
            if (i == 0) {
                tgtPath.startNewSubPath(x, y);
                fillPath.startNewSubPath(x, zeroY);
                fillPath.lineTo(x, y);
            } else {
                tgtPath.lineTo(x, y);
                fillPath.lineTo(x, y);
            }
        }
        fillPath.lineTo(plot.getRight(), zeroY);
        fillPath.closeSubPath();

        g.setColour(juce::Colour(ModernAnalogPalette::accentMid).withAlpha(0.16f));
        g.fillPath(fillPath);

        g.setColour(juce::Colour(ModernAnalogPalette::accentBright).withAlpha(0.28f));
        g.strokePath(tgtPath, juce::PathStrokeType(4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(juce::Colour(ModernAnalogPalette::accentBright));
        g.strokePath(tgtPath, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    g.restoreState();
    g.setColour(juce::Colour(ModernAnalogPalette::borderSubtle));
    g.drawRoundedRectangle(screen, 5.0f, 1.0f);
}

} // namespace openpickup

// Adapted for Pulse from okku007/fxsound-macos (experimental, 5cb48a9), AGPL-3.0. See LICENSE and README.md.
#include "GoniometerView.h"
#include "../PulseTheme.h"
#include <cmath>

GoniometerView::GoniometerView()
{
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void GoniometerView::mouseDown(const juce::MouseEvent&)
{
    fit = !fit;
    envelope = 0;
    updateScale();
    repaint();
}

void GoniometerView::keepRecent(std::vector<float>& dest, const float* src, int numFrames)
{
    if (src == nullptr || numFrames <= 0)
        return;

    const int keep  = juce::jmin(numFrames, kMaxDots);
    const int start = numFrames - keep;      // the newest frames

    dest.assign(src + 2 * start, src + 2 * numFrames);
}

void GoniometerView::setFrames(const float* dry, int numDryFrames,
                               const float* wet, int numWetFrames)
{
    keepRecent(dry_, dry, numDryFrames);
    keepRecent(wet_, wet, numWetFrames);
    updateScale();
    repaint();
}

void GoniometerView::updateScale()
{
    // Measure the same stereo vectors we plot. A common gain preserves the
    // stereo shape and the input/preview ratio without changing correlation.
    float peakSquared = 0;
    for (const auto* samples : { &dry_, &wet_ })
        for (size_t i = 0; i + 1 < samples->size(); i += 2)
            peakSquared = std::max(peakSquared, juce::square((*samples)[i]) + juce::square((*samples)[i + 1]));

    if (peakSquared < 1.0e-8f)
    {
        // Leave silence blank and let the next signal set its own gain immediately.
        envelope = scale = 0;
        return;
    }

    // Catch louder peaks immediately, then ease back to avoid pumping between frames.
    envelope = std::max(std::sqrt(peakSquared), envelope * 0.88f);
    scale = fit ? 0.90f / std::max(envelope, 0.001f) : 1.0f;
}

float GoniometerView::correlation(const std::vector<float>& interleaved)
{
    const size_t frames = interleaved.size() / 2;
    if (frames == 0)
        return 0.0f;

    double sumLR = 0.0, sumLL = 0.0, sumRR = 0.0;

    for (size_t i = 0; i < frames; ++i)
    {
        const double l = interleaved[2 * i];
        const double r = interleaved[2 * i + 1];
        sumLR += l * r;
        sumLL += l * l;
        sumRR += r * r;
    }

    const double denom = std::sqrt(sumLL * sumRR);
    if (denom < 1.0e-9)
        return 0.0f;   // silence: no meaningful correlation

    return static_cast<float>(juce::jlimit(-1.0, 1.0, sumLR / denom));
}

void GoniometerView::plotCloud(juce::Image::BitmapData& pixels, const std::vector<float>& interleaved,
                               juce::Rectangle<float> area, juce::Colour colour, float dotSize) const
{
    const size_t frames = interleaved.size() / 2;
    if (frames == 0 || scale <= 0.0f)
        return;

    const float cx = area.getCentreX();
    const float cy = area.getCentreY();
    const float r  = juce::jmin(area.getWidth(), area.getHeight()) * 0.5f;

    const float k = 0.70710678f;   // 1/sqrt(2)

    const auto ink = colour.getPixelARGB();

    for (size_t i = 0; i < frames; ++i)
    {
        const float l = fit ? interleaved[2 * i] : juce::jlimit(-1.0f, 1.0f, interleaved[2 * i]);
        const float rr = fit ? interleaved[2 * i + 1] : juce::jlimit(-1.0f, 1.0f, interleaved[2 * i + 1]);

        const float x = cx + (rr - l) * k * r * scale;
        const float y = cy - (l + rr) * k * r * scale;

        // Blend each small round dot directly into one transparent layer. This
        // avoids constructing and rasterising up to 2,048 JUCE paths per frame.
        const int ix = juce::roundToInt(std::floor(x));
        const int iy = juce::roundToInt(std::floor(y));
        for (int py = std::max(0, iy - 1); py <= std::min(pixels.height - 1, iy + 1); ++py)
            for (int px = std::max(0, ix - 1); px <= std::min(pixels.width - 1, ix + 1); ++px)
            {
                const float dx = static_cast<float>(px) + 0.5f - x;
                const float dy = static_cast<float>(py) + 0.5f - y;
                const float coverage = 0.5f * (dotSize + 1) - std::sqrt(dx * dx + dy * dy);
                if (coverage > 0)
                    reinterpret_cast<juce::PixelARGB*>(pixels.getPixelPointer(px, py))->blend(
                        ink, static_cast<juce::uint32>(std::min(1.0f, coverage) * 255));
            }
    }
}

void GoniometerView::paint(juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    g.setColour(juce::Colour(PulseTheme::WidgetBackground).withAlpha(1.0f));
    g.fillRoundedRectangle(bounds, 6.0f);

    auto titleArea = bounds.removeFromTop(18.0f).reduced(8.0f, 2.0f);
    auto meterArea = bounds.removeFromBottom(22.0f).reduced(8.0f, 4.0f);
    auto scopeArea = bounds.reduced(8.0f);

    g.setColour(juce::Colour(PulseTheme::DefaultText).withAlpha(0.75f));
    g.setFont(juce::Font(juce::FontOptions(10.0f, juce::Font::bold)));
    g.drawText(fit ? "GONIOMETER  FIT" : "GONIOMETER", titleArea, juce::Justification::centredLeft);

    g.setFont(9.0f);
    g.setColour(juce::Colour(PulseTheme::DefaultText).withAlpha(0.45f));
    if (titleArea.getWidth() >= (fit ? 180 : 155))
        g.drawText("grey = in / red = out", titleArea, juce::Justification::centredRight);

    const float r  = juce::jmin(scopeArea.getWidth(), scopeArea.getHeight()) * 0.5f;
    const float cx = scopeArea.getCentreX();
    const float cy = scopeArea.getCentreY();

    g.setColour(juce::Colour(PulseTheme::Outline).withAlpha(0.35f));
    g.drawEllipse(cx - r, cy - r, 2 * r, 2 * r, 1.0f);
    g.drawVerticalLine  (static_cast<int>(cx), cy - r, cy + r);
    g.drawHorizontalLine(static_cast<int>(cy), cx - r, cx + r);

    if (cloud.getBounds() != getLocalBounds())
        cloud = juce::Image(juce::Image::ARGB, getWidth(), getHeight(), true, juce::SoftwareImageType{});
    cloud.clear(cloud.getBounds());
    {
        juce::Image::BitmapData pixels(cloud, juce::Image::BitmapData::readWrite);
        plotCloud(pixels, dry_, scopeArea, juce::Colour(PulseTheme::DefaultText).withAlpha(0.30f), 1.5f);
        plotCloud(pixels, wet_, scopeArea, juce::Colour(PulseTheme::Accent).withAlpha(0.85f), 2.0f);
    }
    g.setOpacity(1.0f);
    g.drawImageAt(cloud, 0, 0);

    const float k = 0.70710678f;

    struct Axis { float dx, dy; const char* text; };

    const Axis axes[] = {
        {  0.0f, -1.0f, "M"  },     // straight up: mono, L == R
        {    -k, -k,    "L"  },     // upper left:  left channel only
        {     k, -k,    "R"  },     // upper right: right channel only
        { -1.0f,  0.0f, "-"  },     // horizontal:  anti-phase
        {  1.0f,  0.0f, "-"  },
    };

    g.setFont(9.0f);
    g.setColour(juce::Colour(PulseTheme::DefaultText).withAlpha(0.55f));

    for (const auto& a : axes)
        g.drawText(a.text,
                   juce::Rectangle<float>(cx + a.dx * (r + 7.0f) - 6.0f,
                                          cy + a.dy * (r + 7.0f) - 6.0f, 12.0f, 12.0f),
                   juce::Justification::centred);

    const float corr = correlation(wet_);

    g.setColour(juce::Colour(PulseTheme::Outline).withAlpha(0.4f));
    g.drawRoundedRectangle(meterArea, 3.0f, 1.0f);

    const float t = (corr + 1.0f) * 0.5f;
    const float markerX = meterArea.getX() + t * meterArea.getWidth();

    g.setColour(corr < 0.0f ? juce::Colours::orangered : juce::Colour(PulseTheme::Accent).withAlpha(1.0f));
    g.fillRoundedRectangle(markerX - 2.0f, meterArea.getY(), 4.0f, meterArea.getHeight(), 2.0f);

    g.setFont(9.0f);
    g.setColour(juce::Colour(PulseTheme::DefaultText).withAlpha(0.45f));
    g.drawText("-1", meterArea.reduced(4.0f, 0.0f), juce::Justification::centredLeft);
    g.drawText("+1", meterArea.reduced(4.0f, 0.0f), juce::Justification::centredRight);

    g.setColour(juce::Colour(PulseTheme::DefaultText).withAlpha(0.8f));
    g.setFont(10.0f);
    g.drawText("corr " + juce::String(corr, 2),
               meterArea, juce::Justification::centred);
}

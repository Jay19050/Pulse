// Adapted for Pulse from okku007/fxsound-macos (experimental, 5cb48a9), AGPL-3.0. See LICENSE and README.md.
#include "EqGraphView.h"
#include "../PulseTheme.h"
#include "SpectralSmoothing.h"
#include "MonitorSpectrum.h"
#include <array>
#include <cmath>

namespace {
constexpr float kPlotInset = 8.0f;

const juce::Colour kEqCurveColour { 0xffffc857 };

const juce::Colour kPeakHoldColour { 0xffffb3be };

const float kGridFreqs[] = { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f,
                             1000.0f, 2000.0f, 5000.0f, 10000.0f, 20000.0f };

juce::String labelForFreq(float f)
{
    return f >= 1000.0f ? juce::String(static_cast<int>(f / 1000.0f)) + "k"
                        : juce::String(static_cast<int>(f));
}

juce::String preciseFreq(float f)
{
    return f >= 1000.0f ? juce::String(f / 1000.0f, 2) + " kHz"
                        : juce::String(f, 1) + " Hz";
}

struct LegendEntry
{
    juce::Colour colour;
    const char*  text;     // the base caption; peak hold's clear-hint is appended separately
};

std::array<LegendEntry, EqGraphView::kNumTraces> legendEntries()
{
    return { {
        { juce::Colours::white.withAlpha(0.85f),          "IN  - system mix (dBFS)" },
        { juce::Colour(PulseTheme::Accent).withAlpha(1.0f), "OUT - EQ preview (dBFS)" },
        { kPeakHoldColour.withAlpha(0.75f),               "peak hold" },
        { kEqCurveColour,                                 "EQ curve - drag dots to adjust" },
    } };
}
} // namespace

EqGraphView::EqGraphView()
{
    dryDb_.assign(static_cast<size_t>(MonitorSpectrum::kNumPoints), MonitorSpectrum::kFloorDb);
    wetDb_.assign(static_cast<size_t>(MonitorSpectrum::kNumPoints), MonitorSpectrum::kFloorDb);

    refreshDisplay();
    setMouseCursor(juce::MouseCursor::CrosshairCursor);
}

juce::Rectangle<float> EqGraphView::plotArea() const
{
    return getLocalBounds().toFloat()
             .reduced(kPlotInset)
             .withTrimmedBottom(16.0f)      // frequency labels
             .withTrimmedLeft(kLeftGutter); // dBFS scale
}

void EqGraphView::mouseMove(const juce::MouseEvent& e)
{
    const auto plot = plotArea();
    const float x = static_cast<float>(e.position.x);

    const float next = plot.contains(e.position) ? x : -1.0f;

    if (!juce::approximatelyEqual(next, hoverX_))
    {
        hoverX_ = next;
        repaint();
    }
}

void EqGraphView::mouseExit(const juce::MouseEvent&)
{
    if (hoverX_ >= 0.0f)
    {
        hoverX_ = -1.0f;
        repaint();
    }
}

void EqGraphView::setTraceVisible(Trace t, bool visible)
{
    auto& flag = traceVisible_[static_cast<size_t>(t)];

    if (flag == visible)
        return;

    flag = visible;
    repaint();
}

void EqGraphView::setLegendCollapsed(bool collapsed)
{
    if (legendCollapsed_ == collapsed)
        return;

    legendCollapsed_ = collapsed;
    repaint();
}

void EqGraphView::setSmoothingEnabled(bool enabled)
{
    if (smoothingEnabled_ == enabled)
        return;

    smoothingEnabled_ = enabled;
    refreshDisplay();
    repaint();
}

void EqGraphView::scaleSpectrum(const std::vector<float>& source, std::vector<float>& dest) const
{
    if (smoothingEnabled_)
        dest = smoothDb(source, kSmoothHalfWidth);
    else
        dest = source;
    for (auto& db : dest)
        db = juce::jlimit(kBottomDb, kTopDb, kBottomDb + (db - kBottomDb) * appearance.sensitivity);
}

void EqGraphView::refreshDisplay()
{
    // Paint, band markers and the crosshair all use the same transformed samples.
    scaleSpectrum(dryDb_, displayIn);
    if (dryDb_ == wetDb_)
        displayOut = displayIn;
    else
        scaleSpectrum(wetDb_, displayOut);
    scaleSpectrum(peakDb_, displayPeak);
}

juce::Rectangle<float> EqGraphView::smoothChipBounds() const
{
    const auto h = legendHandleBounds();
    return { h.getRight() - 64.0f, h.getY(), 64.0f, h.getHeight() };
}

juce::Rectangle<float> EqGraphView::editBounds() const
{
    return smoothChipBounds().translated(-68.0f, 0.0f);
}

void EqGraphView::mouseDown(const juce::MouseEvent& e)
{
    draggedBand = -1;
    if (editBounds().contains(e.position))
    {
        editingEq = !editingEq;
        setTraceVisible(TraceEqCurve, true);
        repaint();
        return;
    }
    if (smoothChipBounds().contains(e.position))
    {
        setSmoothingEnabled(! smoothingEnabled_);
        return;
    }

    if (legendHandleBounds().contains(e.position))
    {
        setLegendCollapsed(! legendCollapsed_);
        return;
    }

    const int row = legendRowAt(e.position);

    if (row >= 0)
    {
        const auto trace = static_cast<Trace>(row);
        setTraceVisible(trace, ! isTraceVisible(trace));
        return;
    }

    if (legendPanelBounds().contains(e.position))
        return;

    const auto bounds = plotArea();
    if (editingEq && onBandChange && isTraceVisible(TraceEqCurve))
        for (size_t i = 0; i < bands_.size(); ++i)
        {
            const float t = std::log10(bands_[i].frequencyHz / MonitorSpectrum::kMinFreqHz) / 3.0f;
            juce::Point<float> dot { bounds.getX() + bounds.getWidth() * t,
                                     yForGainDb(bands_[i].gainDb, bounds) };
            if (dot.getDistanceFrom(e.position) <= 8.0f)
            {
                draggedBand = static_cast<int>(i);
                if (e.getNumberOfClicks() > 1)
                    onBandChange(i, 0.0f);
                return;
            }
        }

    if (onResetPeaks != nullptr)
        onResetPeaks();
}

int EqGraphView::pointForX(float x, juce::Rectangle<float> plot) const
{
    if (plot.getWidth() <= 0.0f)
        return 0;

    const float t = (x - plot.getX()) / plot.getWidth();
    const int   i = juce::roundToInt(t * static_cast<float>(MonitorSpectrum::kNumPoints - 1));

    return juce::jlimit(0, MonitorSpectrum::kNumPoints - 1, i);
}

void EqGraphView::setSpectra(const std::vector<float>& dryDb, const std::vector<float>& wetDb,
                             const std::vector<float>& peakDb)
{
    dryDb_ = dryDb;
    wetDb_ = wetDb;
    peakDb_ = peakDb;
    refreshDisplay();
    repaint();
}

void EqGraphView::setEqCurve(const std::vector<float>& curveDb,
                             const std::vector<EqCurveModel::Band>& bands)
{
    eqCurveDb_ = curveDb;
    bands_     = bands;
    repaint();
}

float EqGraphView::xForPoint(int pointIndex, juce::Rectangle<float> plot) const
{
    const float t = static_cast<float>(pointIndex)
                  / static_cast<float>(MonitorSpectrum::kNumPoints - 1);
    return plot.getX() + t * plot.getWidth();
}

float EqGraphView::yForDb(float db, juce::Rectangle<float> plot) const
{
    const float t = juce::jlimit(0.0f, 1.0f, (db - kBottomDb) / (kTopDb - kBottomDb));
    return plot.getBottom() - t * plot.getHeight();
}

float EqGraphView::yForGainDb(float gainDb, juce::Rectangle<float> plot) const
{
    const float t = juce::jlimit(-1.0f, 1.0f, gainDb / kMaxGainDb);
    return plot.getCentreY() - t * (plot.getHeight() * 0.5f);
}

void EqGraphView::drawGrid(juce::Graphics& g, juce::Rectangle<float> plot) const
{
    g.setColour(juce::Colour(PulseTheme::Outline).withAlpha(0.35f));

    const float logMin = std::log10(MonitorSpectrum::kMinFreqHz);
    const float logMax = std::log10(MonitorSpectrum::kMaxFreqHz);

    for (const float f : kGridFreqs)
    {
        const float t = (std::log10(f) - logMin) / (logMax - logMin);
        const float x = plot.getX() + t * plot.getWidth();
        g.drawVerticalLine(static_cast<int>(x), plot.getY(), plot.getBottom());
    }

    for (float db = kTopDb; db >= kBottomDb; db -= 20.0f)
    {
        const float y = yForDb(db, plot);
        g.drawHorizontalLine(static_cast<int>(y), plot.getX(), plot.getRight());
    }

    g.setColour(juce::Colour(PulseTheme::DefaultText).withAlpha(0.5f));
    g.setFont(11.0f);

    for (const float f : kGridFreqs)
    {
        const float t = (std::log10(f) - logMin) / (logMax - logMin);
        const float x = plot.getX() + t * plot.getWidth();
        g.drawText(labelForFreq(f),
                   juce::Rectangle<float>(x - 20.0f, plot.getBottom() + 2.0f, 40.0f, 14.0f),
                   juce::Justification::centred);
    }

    g.setFont(10.0f);

    for (float db = kTopDb; db >= kBottomDb; db -= 20.0f)
    {
        g.drawText(juce::String(static_cast<int>(db)),
                   juce::Rectangle<float>(plot.getX() - kLeftGutter,
                                          yForDb(db, plot) - 7.0f,
                                          kLeftGutter - 5.0f, 14.0f),
                   juce::Justification::centredRight);
    }
}

juce::Path EqGraphView::buildSpectrumPath(const std::vector<float>& db,
                                          juce::Rectangle<float> plot) const
{
    juce::Path p;

    const int n = static_cast<int>(db.size());

    if (n == 0)
        return p;

    auto pointAt = [&](int i)
    {
        const int c = juce::jlimit(0, n - 1, i);   // clamp the ends, so no phantom slope
        return juce::Point<float>(xForPoint(c, plot), yForDb(db[static_cast<size_t>(c)], plot));
    };

    p.startNewSubPath(pointAt(0));

    if (n == 1)
        return p;

    for (int i = 0; i < n - 1; ++i)
    {
        const auto p0 = pointAt(i - 1);
        const auto p1 = pointAt(i);
        const auto p2 = pointAt(i + 1);
        const auto p3 = pointAt(i + 2);

        auto c1 = p1 + (p2 - p0) * (1.0f / 6.0f);
        auto c2 = p2 - (p3 - p1) * (1.0f / 6.0f);

        const float lo = juce::jmin(p1.y, p2.y);
        const float hi = juce::jmax(p1.y, p2.y);

        c1.y = juce::jlimit(lo, hi, c1.y);
        c2.y = juce::jlimit(lo, hi, c2.y);

        p.cubicTo(c1, c2, p2);
    }

    return p;
}

void EqGraphView::drawGainAxis(juce::Graphics& g, juce::Rectangle<float> plot) const
{
    const float zeroY = yForGainDb(0.0f, plot);

    g.setColour(kEqCurveColour.withAlpha(0.30f));
    g.drawHorizontalLine(static_cast<int>(zeroY), plot.getX(), plot.getRight());

    g.setColour(kEqCurveColour.withAlpha(0.65f));
    g.setFont(10.0f);

    for (const float gain : { kMaxGainDb, 0.0f, -kMaxGainDb })
    {
        g.drawText(juce::String(gain > 0.0f ? "+" : "") + juce::String(static_cast<int>(gain)) + " dB",
                   juce::Rectangle<float>(plot.getRight() - 44.0f,
                                          yForGainDb(gain, plot) + (gain > 0 ? 1.0f : -15.0f), 42.0f, 14.0f),
                   juce::Justification::centredRight);
    }
}

#if JUCE_LINUX
void EqGraphView::paintGridLayer(juce::Graphics& g, juce::Rectangle<float> plot, juce::Colour background)
{
    const auto scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto size = (getLocalBounds().toFloat() * scale).getSmallestIntegerContainer();
    if (size.isEmpty())
        return;

    if (size != gridLayer.getBounds() || gridBackground != background || !juce::approximatelyEqual(gridScale, scale))
    {
        gridScale = scale;
        gridBackground = background;
        gridLayer = juce::Image(juce::Image::ARGB, size.getWidth(), size.getHeight(), true, juce::SoftwareImageType{});
        juce::Graphics layer(gridLayer);
        layer.addTransform(juce::AffineTransform::scale(scale));
        layer.setColour(background);
        layer.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);
        drawGrid(layer, plot);
    }
    g.setOpacity(1.0f);
    g.drawImageTransformed(gridLayer, juce::AffineTransform::scale(1.0f / scale));
}
#endif

void EqGraphView::paint(juce::Graphics& g)
{
    const auto plot = plotArea();

    const float shade = (appearance.background - 0.5f) * 0.13f;
    const auto background = juce::Colour(PulseTheme::WidgetBackground).withBrightness(24.0f / 255.0f + shade);
#if JUCE_LINUX
    paintGridLayer(g, plot, background);
#else
    g.setColour(background);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);

    drawGrid(g, plot);
#endif

    drawLegendBackdrop(g, plot);

    if (traceVisible_[static_cast<size_t>(TraceOut)])
    {
        const auto wetFill = juce::Colour(PulseTheme::Accent);
        const juce::Path wetStroke = buildSpectrumPath(displayOut, plot);

        juce::Path wetFilled = wetStroke;
        wetFilled.lineTo(plot.getRight(), plot.getBottom());
        wetFilled.lineTo(plot.getX(),     plot.getBottom());
        wetFilled.closeSubPath();

        g.setGradientFill(juce::ColourGradient(wetFill.withAlpha(0.55f * appearance.brightness), plot.getX(), plot.getY(),
                                               wetFill.withAlpha(0.05f), plot.getX(), plot.getBottom(),
                                               false));
        g.fillPath(wetFilled);

        g.setColour(wetFill.withAlpha(juce::jmin(1.0f, 0.95f * appearance.brightness)));
        g.strokePath(wetStroke, juce::PathStrokeType(1.6f));
    }

    if (traceVisible_[static_cast<size_t>(TracePeakHold)] && ! peakDb_.empty())
    {
        g.setColour(kPeakHoldColour.withAlpha(juce::jmin(1.0f, 0.75f * appearance.peakIntensity)));
        g.strokePath(buildSpectrumPath(displayPeak, plot), juce::PathStrokeType(1.0f));
    }

    if (traceVisible_[static_cast<size_t>(TraceIn)])
    {
        g.setColour(juce::Colours::white.withAlpha(0.85f));
        g.strokePath(buildSpectrumPath(displayIn, plot), juce::PathStrokeType(1.6f));
    }


    // In live mode the amber line is the strongest output level in each
    // octave, on the left dBFS axis. Editing uses the actual gain axis.
    if (isTraceVisible(TraceEqCurve) && !editingEq && !bands_.empty())
    {
        const auto& levels = displayOut;
        std::vector<juce::Point<float>> dots;
        dots.reserve(bands_.size());
        size_t point = 0;
        for (size_t i = 0; i < bands_.size(); ++i)
        {
            const float centre = bands_[i].frequencyHz;
            const float upper = i + 1 < bands_.size() ? std::sqrt(centre * bands_[i + 1].frequencyHz)
                                                       : MonitorSpectrum::kMaxFreqHz + 1;
            float db = kBottomDb;
            while (point < levels.size() && MonitorSpectrum::frequencyForPoint(static_cast<int>(point)) < upper)
                db = std::max(db, levels[point++]);
            const float t = std::log10(centre / MonitorSpectrum::kMinFreqHz) / 3.0f;
            dots.emplace_back(plot.getX() + t * plot.getWidth(), yForDb(db, plot));
        }

        juce::Path curve;
        curve.startNewSubPath(dots.front());
        for (size_t i = 1; i < dots.size(); ++i)
        {
            const auto a = dots[i - 1], b = dots[i];
            const float mid = (a.x + b.x) * 0.5f;
            curve.cubicTo(mid, a.y, mid, b.y, b.x, b.y);
        }
        g.setColour(kEqCurveColour.withAlpha(0.85f));
        g.strokePath(curve, juce::PathStrokeType(1.5f));
        for (const auto& dot : dots)
            g.fillEllipse(dot.x - 2.5f, dot.y - 2.5f, 5.0f, 5.0f);
    }
    else if (isTraceVisible(TraceEqCurve))
    {
        if (! eqCurveDb_.empty())
        {
            juce::Path curve;
            curve.startNewSubPath(xForPoint(0, plot), yForGainDb(eqCurveDb_[0], plot));

            for (int i = 1; i < static_cast<int>(eqCurveDb_.size()); ++i)
                curve.lineTo(xForPoint(i, plot), yForGainDb(eqCurveDb_[static_cast<size_t>(i)], plot));

            g.setColour(kEqCurveColour);
            g.strokePath(curve, juce::PathStrokeType(2.0f));
        }

        const float logMin = std::log10(MonitorSpectrum::kMinFreqHz);
        const float logMax = std::log10(MonitorSpectrum::kMaxFreqHz);

        for (const auto& band : bands_)
        {
            if (band.frequencyHz <= 0.0f)
                continue;

            const float t = (std::log10(band.frequencyHz) - logMin) / (logMax - logMin);
            const float x = plot.getX() + juce::jlimit(0.0f, 1.0f, t) * plot.getWidth();
            const float y = yForGainDb(band.gainDb, plot);

            g.setColour(kEqCurveColour);
            g.fillEllipse(x - 4.0f, y - 4.0f, 8.0f, 8.0f);

            g.setColour(juce::Colour(PulseTheme::WindowBackground).withAlpha(1.0f));
            g.drawEllipse(x - 4.0f, y - 4.0f, 8.0f, 8.0f, 1.5f);
        }
    }

    if (editingEq && isTraceVisible(TraceEqCurve))
        drawGainAxis(g, plot);
    drawLegendForeground(g, plot);
    drawHoverReadout(g, plot);
}

std::vector<EqGraphView::ReadoutRow> EqGraphView::readoutRowsAt(int pointIndex) const
{
    std::vector<ReadoutRow> rows;

    if (pointIndex < 0
        || pointIndex >= static_cast<int>(dryDb_.size())
        || pointIndex >= static_cast<int>(wetDb_.size()))
        return rows;

    const auto idx = static_cast<size_t>(pointIndex);


    rows.reserve(3);

    rows.push_back({ juce::Colour(PulseTheme::DefaultText),
                     preciseFreq(MonitorSpectrum::frequencyForPoint(pointIndex)) });

    if (traceVisible_[static_cast<size_t>(TraceIn)])
        rows.push_back({ juce::Colours::white.withAlpha(0.85f),
                         "IN   " + juce::String(displayIn[idx], 1) + " dB" });

    if (traceVisible_[static_cast<size_t>(TraceOut)])
        rows.push_back({ juce::Colour(PulseTheme::Accent),
                         "OUT  " + juce::String(displayOut[idx], 1) + " dB" });

    return rows;
}

void EqGraphView::drawHoverReadout(juce::Graphics& g, juce::Rectangle<float> plot) const
{
    if (hoverX_ < 0.0f)
        return;

    const int i = pointForX(hoverX_, plot);

    const auto rows = readoutRowsAt(i);

    if (rows.empty())
        return;

    const auto idx = static_cast<size_t>(i);
    const float x  = xForPoint(i, plot);   // snap to the point, not the raw cursor

    g.setColour(juce::Colours::white.withAlpha(0.35f));
    g.drawVerticalLine(static_cast<int>(x), plot.getY(), plot.getBottom());

    if (traceVisible_[static_cast<size_t>(TraceIn)])
    {
        g.setColour(juce::Colours::white.withAlpha(0.9f));
        g.fillEllipse(x - 2.5f, yForDb(displayIn[idx], plot) - 2.5f, 5.0f, 5.0f);
    }

    if (traceVisible_[static_cast<size_t>(TraceOut)])
    {
        g.setColour(juce::Colour(PulseTheme::Accent));
        g.fillEllipse(x - 2.5f, yForDb(displayOut[idx], plot) - 2.5f, 5.0f, 5.0f);
    }

    if (rows.size() < 2)
        return;

    constexpr float kBoxW = 108.0f;
    const float     kBoxH = 12.0f + 15.0f * static_cast<float>(rows.size());

    const bool  flip = x + 10.0f + kBoxW > plot.getRight();
    const float boxX = flip ? x - 10.0f - kBoxW : x + 10.0f;

    auto box = juce::Rectangle<float>(boxX, plot.getBottom() - kBoxH - 6.0f, kBoxW, kBoxH);

    g.setColour(juce::Colour(PulseTheme::WindowBackground).withAlpha(0.92f));
    g.fillRoundedRectangle(box, 4.0f);

    g.setColour(juce::Colour(PulseTheme::Outline).withAlpha(0.6f));
    g.drawRoundedRectangle(box, 4.0f, 1.0f);

    auto row = box.reduced(8.0f, 6.0f).removeFromTop(15.0f);

    g.setFont(11.0f);

    for (const auto& r : rows)
    {
        g.setColour(r.colour);
        g.drawText(r.text, row, juce::Justification::centredLeft);
        row.translate(0.0f, 15.0f);
    }
}

juce::Rectangle<float> EqGraphView::legendHandleBounds() const
{
    const auto plot = plotArea();
    return { plot.getX() + 8.0f, plot.getY() + 6.0f, 280.0f, 14.0f };
}

juce::Rectangle<float> EqGraphView::legendRowBounds(int index) const
{
    return legendHandleBounds().translated(0.0f, 15.0f * static_cast<float>(index + 1));
}

juce::Rectangle<float> EqGraphView::legendPanelBounds() const
{
    const auto handle = legendHandleBounds();
    const int  rows   = legendCollapsed_ ? 1 : (kNumTraces + 1);

    return { handle.getX() - 5.0f, handle.getY() - 4.0f,
             handle.getWidth() + 10.0f, 15.0f * static_cast<float>(rows) + 6.0f };
}

int EqGraphView::legendRowAt(juce::Point<float> p) const
{
    if (legendCollapsed_)
        return -1;

    const auto panel = legendPanelBounds();

    if (! panel.contains(p))
        return -1;

    if (legendHandleBounds().contains(p))
        return -1;

    for (int i = 0; i < kNumTraces; ++i)
        if (legendRowBounds(i).contains(p))
            return i;

    const auto  row0 = legendRowBounds(0);
    const float rel  = (p.y - row0.getY()) / 15.0f;

    return juce::jlimit(0, kNumTraces - 1, static_cast<int>(std::round(rel)));
}

void EqGraphView::drawLegendBackdrop(juce::Graphics& g, juce::Rectangle<float>) const
{
    g.setColour(juce::Colour(PulseTheme::WindowBackground).withAlpha(0.78f));
    g.fillRoundedRectangle(legendPanelBounds(), 4.0f);
}

void EqGraphView::drawLegendForeground(juce::Graphics& g, juce::Rectangle<float>) const
{
    const auto entries = legendEntries();

    g.setColour(juce::Colour(PulseTheme::WindowBackground).withAlpha(0.35f));
    g.fillRoundedRectangle(legendPanelBounds(), 4.0f);

    g.setFont(11.0f);

    g.setColour(juce::Colour(PulseTheme::DefaultText).withAlpha(0.85f));
    g.drawText(legendCollapsed_ ? "legend  >" : "legend  v",
               legendHandleBounds(), juce::Justification::centredLeft);

    g.setColour(juce::Colour(PulseTheme::DefaultText).withAlpha(smoothingEnabled_ ? 0.85f : 0.35f));
    g.drawText("smooth", smoothChipBounds(), juce::Justification::centredRight);
    g.setColour(kEqCurveColour);
    g.drawText(editingEq ? "Done" : "Edit EQ", editBounds(), juce::Justification::centred);

    if (legendCollapsed_)
        return;

    for (int i = 0; i < kNumTraces; ++i)
    {
        const auto& e   = entries[static_cast<size_t>(i)];
        const auto  row = legendRowBounds(i);
        const bool  on  = traceVisible_[static_cast<size_t>(i)];

        g.setColour(e.colour.withMultipliedAlpha(on ? 1.0f : 0.22f));

        g.fillRect(row.getX(), row.getCentreY() - 1.5f, 14.0f, 3.0f);

        juce::String text = e.text;
        if (i == TraceEqCurve && !editingEq)
            text = "Live bands - output (dBFS)";

        if (i == TracePeakHold && on)
            text += " - click plot to clear";

        g.setColour(juce::Colour(PulseTheme::DefaultText).withAlpha(on ? 0.85f : 0.35f));
        g.drawText(text, row.withTrimmedLeft(20.0f), juce::Justification::centredLeft);
    }
}

void EqGraphView::mouseDrag(const juce::MouseEvent& e)
{
    const auto plot = plotArea();
    if (draggedBand >= 0 && onBandChange && plot.getHeight() > 0)
        onBandChange(static_cast<size_t>(draggedBand),
                     (plot.getCentreY() - e.position.y) * 2 * kMaxGainDb / plot.getHeight());
}

void EqGraphView::mouseUp(const juce::MouseEvent& e)
{
    // A busy display can coalesce the last drag event. Commit the release position.
    if (draggedBand >= 0 && e.mouseWasDraggedSinceMouseDown())
        mouseDrag(e);
    draggedBand = -1;
}

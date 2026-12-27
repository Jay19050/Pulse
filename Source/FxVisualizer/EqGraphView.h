// Adapted for Pulse from okku007/fxsound-macos (experimental, 5cb48a9), AGPL-3.0. See LICENSE and README.md.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <array>
#include <functional>
#include <vector>
#include "EqCurveModel.h"
#include "../VisualizerSettings.h"

class EqGraphView : public juce::Component
{
public:
    EqGraphView();
    VisualizerSettings appearance;
    void setAppearance(const VisualizerSettings& settings)
    {
        appearance = settings;
        refreshDisplay();
        repaint();
    }

    enum Trace { TraceIn = 0, TraceOut, TracePeakHold, TraceEqCurve };

    static constexpr int kNumTraces = TraceEqCurve + 1;

    bool isTraceVisible(Trace t) const noexcept { return traceVisible_[static_cast<size_t>(t)]; }
    void setTraceVisible(Trace t, bool visible);

    void setSpectra(const std::vector<float>& dryDb, const std::vector<float>& wetDb,
                    const std::vector<float>& peakDb);

    std::function<void()> onResetPeaks;

    void setEqCurve(const std::vector<float>& curveDb,
                    const std::vector<EqCurveModel::Band>& bands);

    void paint(juce::Graphics& g) override;

    juce::Path buildSpectrumPath(const std::vector<float>& db,
                                 juce::Rectangle<float> plot) const;

    juce::Rectangle<float> plotArea() const;

    juce::Rectangle<float> legendRowBounds(int index) const;
    juce::Rectangle<float> legendPanelBounds() const;

    juce::Rectangle<float> legendHandleBounds() const;

    int legendRowAt(juce::Point<float> p) const;

    bool isLegendCollapsed() const noexcept { return legendCollapsed_; }
    void setLegendCollapsed(bool collapsed);

    bool isSmoothingEnabled() const noexcept { return smoothingEnabled_; }
    void setSmoothingEnabled(bool enabled);

    juce::Rectangle<float> smoothChipBounds() const;

    struct ReadoutRow
    {
        juce::Colour colour;
        juce::String text;
    };

    std::vector<ReadoutRow> readoutRowsAt(int pointIndex) const;

    void mouseMove(const juce::MouseEvent& e) override;
    void mouseExit(const juce::MouseEvent& e) override;
    std::function<void(size_t, float)> onBandChange;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent& e) override;

private:
    float xForPoint(int pointIndex, juce::Rectangle<float> plot) const;
    float yForDb(float db, juce::Rectangle<float> plot) const;
    float yForGainDb(float gainDb, juce::Rectangle<float> plot) const;

    int pointForX(float x, juce::Rectangle<float> plot) const;

    void drawGrid(juce::Graphics& g, juce::Rectangle<float> plot) const;

    void drawLegendBackdrop(juce::Graphics& g, juce::Rectangle<float> plot) const;
    void drawLegendForeground(juce::Graphics& g, juce::Rectangle<float> plot) const;

    void drawHoverReadout(juce::Graphics& g, juce::Rectangle<float> plot) const;

    void refreshDisplay();
    void scaleSpectrum(const std::vector<float>& source, std::vector<float>& dest) const;
    std::vector<float> displayIn, displayOut, displayPeak;

#if JUCE_LINUX
    void paintGridLayer(juce::Graphics&, juce::Rectangle<float> plot, juce::Colour background);
    juce::Image gridLayer;
    juce::Colour gridBackground;
    float gridScale = 0;
#endif

    void drawGainAxis(juce::Graphics& g, juce::Rectangle<float> plot) const;

    static constexpr float kTopDb    = 0.0f;
    static constexpr float kBottomDb = -90.0f;
    static constexpr float kMaxGainDb = 15.0f;   // a little headroom past the ±12 dB range

    static constexpr float kLeftGutter = 32.0f;

    static constexpr int kSmoothHalfWidth = 4;

    std::vector<float> dryDb_, wetDb_, peakDb_;
    std::vector<float> eqCurveDb_;
    std::vector<EqCurveModel::Band> bands_;

    std::array<bool, kNumTraces> traceVisible_ = { true, true, true, true };

    bool legendCollapsed_ = false;

    bool smoothingEnabled_ = false;

    juce::Rectangle<float> editBounds() const;
    bool editingEq = false;
    int draggedBand = -1;
    float hoverX_ = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EqGraphView)
};

#pragma once
#include "VisualizerMode.h"
#include "MonitorFrames.h"
#include "FxVisualizer/EqGraphView.h"
#include "FxVisualizer/MonitorSpectrum.h"

class VisualizerComponent final : public VisualizerMode
{
public:
    VisualizerComponent(MonitorFrames&, PreviewEq&);
    juce::String getModeName() const override { return "Spectrum"; }
    void resized() override { graph.setBounds(getLocalBounds()); }
    void prepare(double rate) override;
    void visibilityChanged() override
    {
        if (!isVisible())
        {
            input.clear();
            output.clear();
        }
    }
    void setAppearance(const VisualizerSettings& settings) override
    {
        graph.setAppearance(settings);
    }
    void updateData(const SpectrumAnalyzer::Snapshot&, const std::vector<float>&) override;

private:
    void refreshCurve();
    MonitorFrames& frames;
    PreviewEq& preview;
    MonitorSpectrum input, output;
    EqGraphView graph;
};

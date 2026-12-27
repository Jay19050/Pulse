#include "VisualizerComponent.h"

VisualizerComponent::VisualizerComponent(MonitorFrames& block, PreviewEq& eq)
    : frames(block), preview(eq)
{
    addAndMakeVisible(graph);
    graph.onResetPeaks = [this] { output.resetPeaks(); };
    graph.onBandChange = [this](size_t i, float db)
    {
        preview.setGain(i, db);
        refreshCurve();
    };
    refreshCurve();
}

void VisualizerComponent::refreshCurve()
{
    graph.setEqCurve(EqCurveModel::computeCurveDb(preview.bands, MonitorSpectrum::kNumPoints,
                     MonitorSpectrum::kMinFreqHz, MonitorSpectrum::kMaxFreqHz), preview.bands);
}

void VisualizerComponent::prepare(double rate)
{
    preview.prepare(rate);
    input.setSampleRate(rate);
    output.setSampleRate(rate);
    refreshCurve();
}

void VisualizerComponent::updateData(const SpectrumAnalyzer::Snapshot&, const std::vector<float>&)
{
    input.pushInterleavedStereo(frames.input.data(), frames.count);
    output.pushInterleavedStereo(frames.output.data(), frames.count);
    input.update(graph.appearance.smoothing);
    output.update(graph.appearance.smoothing);
    const auto& dry = input.getMagnitudesDb();
    const auto& wet = output.getMagnitudesDb();
    graph.setSpectra(dry, wet, output.getPeakDb());
}

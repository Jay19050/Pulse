#pragma once
#include <JuceHeader.h>
#include "FxVisualizer/EqCurveModel.h"
#include <array>

// Single capture writer and message-thread reader. Each pair is consumed once,
// even when a display tick spans multiple audio callbacks.
class MonitorFrames
{
public:
    static constexpr int capacity = 8192;
    using Block = std::array<float, 2 * capacity>;
    Block input {}, output {};
    int count = 0;

    void push(const float* left, const float* right, int n) noexcept
    {
        auto write = fifo.write(n);
        size_t i = 0;
        write.forEach([&](int index)
        {
            const auto slot = static_cast<size_t>(index);
            ring[2 * slot] = left[i];
            ring[2 * slot + 1] = right[i++];
        });
    }

    void drain(bool connected)
    {
        auto read = fifo.read(capacity);
        size_t i = 0;
        read.forEach([&](int index)
        {
            const auto slot = static_cast<size_t>(index);
            input[i++] = ring[2 * slot];
            input[i++] = ring[2 * slot + 1];
        });
        count = connected ? static_cast<int>(i / 2) : 0;
    }

private:
    juce::AbstractFifo fifo { capacity + 1 };
    std::array<float, 2 * (capacity + 1)> ring {};
};

// EQ runs only on the display thread. No samples are sent back to playback.
class PreviewEq
{
public:
    std::vector<EqCurveModel::Band> bands {
        { 31.25f, 0 }, { 62.5f, 0 }, { 125, 0 }, { 250, 0 }, { 500, 0 },
        { 1000, 0 }, { 2000, 0 }, { 4000, 0 }, { 8000, 0 }, { 16000, 0 }
    };

    void prepare(double rate)
    {
        sampleRate = rate > 0 ? rate : 48000;
        for (size_t i = 0; i < bands.size(); ++i)
            setGain(i, bands[i].gainDb);
    }

    void setGain(size_t i, float db)
    {
        auto& band = bands[i];
        band.gainDb = band.frequencyHz < sampleRate / 2 ? juce::jlimit(-12.0f, 12.0f, db) : 0;
        if (juce::approximatelyEqual(band.gainDb, 0.0f))
            return;
        auto coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter(
            sampleRate, band.frequencyHz, EqCurveModel::inferQ(bands, static_cast<int>(i)),
            juce::Decibels::decibelsToGain(band.gainDb));
        for (auto& filter : filters[i])
        {
            filter.coefficients = coefficients;
            filter.reset();
        }
    }

    void process(MonitorFrames& frames)
    {
        juce::ScopedNoDenormals guard;
        std::copy_n(frames.input.begin(), frames.count * 2, frames.output.begin());
        for (size_t i = 0; i < bands.size(); ++i)
            if (!juce::approximatelyEqual(bands[i].gainDb, 0.0f))
                for (size_t j = 0; j < static_cast<size_t>(frames.count) * 2; ++j)
                    frames.output[j] = filters[i][j % 2].processSample(frames.output[j]);
    }

private:
    double sampleRate = 48000;
    std::array<std::array<juce::dsp::IIR::Filter<float>, 2>, 10> filters;
};

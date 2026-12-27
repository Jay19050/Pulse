// Adapted for Pulse from okku007/fxsound-macos (experimental, 5cb48a9), AGPL-3.0. See LICENSE and README.md.
#pragma once
#include <juce_dsp/juce_dsp.h>
#include <vector>

class MonitorSpectrum
{
public:
    static constexpr int   kFftOrder  = 11; // 21 ms Hann centre at 48 kHz
    static constexpr int   kFftSize   = 1 << kFftOrder;
    static constexpr int   kNumPoints = 256;          // log-spaced display points
    static constexpr float kMinFreqHz = 20.0f;
    static constexpr float kMaxFreqHz = 20000.0f;
    static constexpr float kFloorDb   = -90.0f;

    MonitorSpectrum();

    void setSampleRate(double newSampleRate);

    void pushInterleavedStereo(const float* samples, int numFrames);

    void update(float smoothing = 0.18f);

    void resetPeaks();
    void clear();

    const std::vector<float>& getMagnitudesDb() const noexcept { return smoothedDb; }

    const std::vector<float>& getPeakDb() const noexcept { return peakDb; }

    static float frequencyForPoint(int pointIndex);

private:
    void rebuildPointMap();

    juce::dsp::FFT fft { kFftOrder };
    juce::dsp::WindowingFunction<float> window
        { static_cast<size_t>(kFftSize), juce::dsp::WindowingFunction<float>::hann };

    double sampleRate = 48000.0;

    std::vector<float> inputRing;    // kFftSize mono samples
    int   writePos = 0;

    std::vector<float> fftData;      // 2 * kFftSize (JUCE needs the doubled buffer)
    std::vector<float> smoothedDb;   // kNumPoints
    std::vector<float> peakDb;       // kNumPoints

    std::vector<int> binStart, binEnd;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MonitorSpectrum)
};

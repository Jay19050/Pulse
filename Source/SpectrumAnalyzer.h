#pragma once

#include <JuceHeader.h>
#include <atomic>

class SpectrumAnalyzer
{
public:
    static constexpr int fftOrder = 11;
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr int spectrumPoints = 512;

    struct Snapshot
    {
        std::array<float, spectrumPoints> fast {};
        std::array<float, spectrumPoints> slow {};
        std::array<float, spectrumPoints> peak {};
        float level = 0.0f;
        bool active = false;
    };

    SpectrumAnalyzer();

    void prepare(double newSampleRate);
    void pushStereo(const float* left, const float* right, int numSamples);

    // Clears the decaying peak-hold trace. Called when the user clicks the
    // spectrum plot - a peak hold with no way to clear it just shows the loudest
    // thing that ever happened, not the loudest thing that happened recently.
    void resetPeakHold();

    Snapshot getSnapshot() const;

private:
    void processBlock();
    void rebuildFrequencyMapping();
    void applyPendingCommands();
    void publishSnapshot() noexcept;

    double sampleRate = 48000.0;

    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window {
        fftSize,
        juce::dsp::WindowingFunction<float>::hann,
        false
    };

    std::array<float, fftSize> fifo {};
    std::array<float, fftSize * 2> fftData {};
    int fifoIndex = 0;

    // Log-frequency bin mapping (which FFT bin pair each of the 512 spectrum
    // points interpolates between, and the interpolation fraction). This
    // only depends on sampleRate/fftSize/spectrumPoints - none of which
    // change between prepare() calls - so it's computed once there instead
    // of every processBlock() call. processBlock() runs on the audio thread
    // (pushStereo() is called directly from the WASAPI callback), and this
    // used to involve two std::pow() calls per point, per block: with 50%
    // overlap at a 2048-point FFT, that's roughly 512 * 2 * ~47 blocks/sec
    // ≈ 48,000 pow() calls/sec of avoidable work sitting on the real-time
    // audio path.
    std::array<int, spectrumPoints> binIndex0 {};
    std::array<float, spectrumPoints> binFrac {};

    std::array<float, spectrumPoints> fast {};
    std::array<float, spectrumPoints> slow {};
    std::array<float, spectrumPoints> peakHold {};
    float currentLevel = 0.0f;
    bool active = false;

    // The capture thread owns the FFT state. The UI reads this atomic
    // publication without taking a lock that could stall audio capture.
    std::array<std::atomic<float>, spectrumPoints> publishedFast {};
    std::array<std::atomic<float>, spectrumPoints> publishedSlow {};
    std::array<std::atomic<float>, spectrumPoints> publishedPeak {};
    std::atomic<float> publishedLevel { 0.0f };
    std::atomic<bool> publishedActive { false };
    std::atomic<double> requestedSampleRate { 48000.0 };
    std::atomic<bool> prepareRequested { true };
    std::atomic<bool> clearPeakRequested { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SpectrumAnalyzer)
};

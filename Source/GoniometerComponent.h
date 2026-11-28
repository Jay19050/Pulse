#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>

// Stereo phase scope (Lissajous / vector scope), restyled to match the FxSound Mac
// reference: a dot-cloud plot of raw (L, R) sample pairs rotated 45 degrees, a
// reference circle + crosshair, edge axis labels, and a correlation meter.
//
// Pulse has only one signal (no dry/wet), so - unlike the reference, which plots a
// dim "dry" cloud alongside a bright "wet" cloud - this only ever plots one cloud,
// in the accent colour.
class GoniometerComponent final : public juce::Component, private juce::Timer
{
public:
    GoniometerComponent();

    void pushStereo(const float* left, const float* right, int numSamples);
    void setActive(bool shouldBeActive);

    void paint(juce::Graphics&) override;

private:
    void timerCallback() override;
    void clearTrace();

    static float correlation(const float* interleavedLR, size_t frames);

    // Most recent interleaved (L, R) sample pairs. Atomic samples allow paint
    // and capture to exchange data without making the audio thread wait.
    static constexpr int kMaxDots = 2048;
    std::array<std::atomic<float>, kMaxDots * 2> recent {};
    std::atomic<int> recentFrames { 0 };

    std::atomic<bool> active { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GoniometerComponent)
};

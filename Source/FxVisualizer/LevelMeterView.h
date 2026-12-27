// Adapted for Pulse from okku007/fxsound-macos (experimental, 5cb48a9), AGPL-3.0. See LICENSE and README.md.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_basics/juce_audio_basics.h>   // juce::Decibels

class LevelMeterView : public juce::Component
{
public:
    LevelMeterView();

    void setFrames(const float* dry, int numDryFrames,
                   const float* wet, int numWetFrames);

    void paint(juce::Graphics& g) override;

private:
    struct Levels
    {
        float peakDb = -100.0f;
        float rmsDb  = -100.0f;
    };

    static Levels analyse(const float* interleaved, int numFrames);
    static int    countClips(const float* interleaved, int numFrames);

    void drawMeter(juce::Graphics& g, juce::Rectangle<float> area,
                   const Levels& levels, const juce::String& label) const;

    static constexpr float kClipThreshold = 0.999f;
    static constexpr float kMinDb = -60.0f;

    static constexpr float kRelease = 0.15f;

    Levels in_, out_;
    int clipCount_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LevelMeterView)
};

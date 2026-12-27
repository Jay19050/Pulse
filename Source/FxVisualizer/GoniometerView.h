// Adapted for Pulse from okku007/fxsound-macos (experimental, 5cb48a9), AGPL-3.0. See LICENSE and README.md.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <vector>

class GoniometerView : public juce::Component
{
public:
    GoniometerView();

    void setFrames(const float* dry, int numDryFrames,
                   const float* wet, int numWetFrames);

    void mouseDown(const juce::MouseEvent&) override;
    void paint(juce::Graphics& g) override;

private:
    static constexpr int kMaxDots = 1024;

    static float correlation(const std::vector<float>& interleaved);
    void updateScale();
    bool fit = true;
    float envelope = 0;
    float scale = 1;
    juce::Image cloud;
    void plotCloud(juce::Image::BitmapData& pixels, const std::vector<float>& interleaved,
                   juce::Rectangle<float> area, juce::Colour colour, float dotSize) const;

    static void keepRecent(std::vector<float>& dest, const float* src, int numFrames);

    std::vector<float> dry_, wet_;   // interleaved stereo

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(GoniometerView)
};

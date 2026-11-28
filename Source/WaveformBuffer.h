#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <array>
#include <cstdint>
#include <vector>

// A short, continuously-scrolling window of raw mono audio, for the Waveform
// (oscilloscope) mode.
//
// This is deliberately separate from SpectrumAnalyzer: the spectrum's FFT
// fifo is windowed and consumed in 50%-overlapping chunks, which is the wrong
// shape of data for "draw the last N milliseconds of the actual waveform".
// Unlike GoniometerComponent's dot cloud (replaced wholesale every callback,
// since a scope only needs "what just happened"), this is a real ring buffer
// so the trace scrolls continuously instead of jumping between blocks.
class WaveformBuffer
{
public:
    // ~1 second at 48 kHz. Plenty for any on-screen window the mode asks for;
    // memory cost is trivial (a few hundred KB of floats).
    static constexpr int capacity = 1 << 16;

    WaveformBuffer();

    void push(const float* left, const float* right, int numSamples);

    // Fills `out` with the most recent `numSamples` samples, oldest first.
    // Resizes `out` if needed but never shrinks its capacity, so a caller
    // that reuses the same vector every tick (see MainComponent) allocates
    // once at most, on the very first call, and never again afterward - not
    // once per tick regardless of which visualizer mode happens to be
    // active. If fewer than `numSamples` have ever been pushed, `out` ends
    // up shorter.
    void getRecent(int numSamples, std::vector<float>& out) const;

    void clear();

private:
    std::array<std::atomic<float>, capacity> ring {};
    uint64_t writeCount = 0; // capture-thread-owned absolute sample cursor
    std::atomic<uint64_t> publishedWriteCount { 0 };
    std::atomic<bool> clearRequested { false };
};

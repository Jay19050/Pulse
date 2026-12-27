// Adapted for Pulse from okku007/fxsound-macos (experimental, 5cb48a9), AGPL-3.0. See LICENSE and README.md.
#include "MonitorSpectrum.h"
#include <cmath>

namespace {
// Keep the leading edge of a beat on the current frame. Higher smoothing
// settings deliberately soften attacks, with a slower release to limit jitter.
constexpr float kRelease = 0.48f;

constexpr float kPeakDecayDb = 0.25f;
} // namespace

MonitorSpectrum::MonitorSpectrum()
{
    inputRing.assign(static_cast<size_t>(kFftSize), 0.0f);
    fftData.assign(static_cast<size_t>(2 * kFftSize), 0.0f);
    smoothedDb.assign(static_cast<size_t>(kNumPoints), kFloorDb);
    peakDb.assign(static_cast<size_t>(kNumPoints), kFloorDb);
    binStart.assign(static_cast<size_t>(kNumPoints), 0);
    binEnd.assign(static_cast<size_t>(kNumPoints), 0);
    rebuildPointMap();
}

void MonitorSpectrum::resetPeaks()
{
    peakDb = smoothedDb;
}

float MonitorSpectrum::frequencyForPoint(int pointIndex)
{
    const float t = static_cast<float>(pointIndex) / static_cast<float>(kNumPoints - 1);
    return kMinFreqHz * std::pow(kMaxFreqHz / kMinFreqHz, t);
}

void MonitorSpectrum::clear()
{
    std::fill(inputRing.begin(), inputRing.end(), 0.0f);
    std::fill(smoothedDb.begin(), smoothedDb.end(), kFloorDb);
    peakDb = smoothedDb;
    writePos = 0;
}

void MonitorSpectrum::setSampleRate(double newSampleRate)
{
    clear();
    if (newSampleRate <= 0.0 || std::abs(newSampleRate - sampleRate) < 1.0)
        return;

    sampleRate = newSampleRate;
    rebuildPointMap();
}

void MonitorSpectrum::rebuildPointMap()
{
    const int   numBins  = kFftSize / 2;
    const float binWidth = static_cast<float>(sampleRate) / static_cast<float>(kFftSize);

    for (int p = 0; p < kNumPoints; ++p)
    {
        const float lo = frequencyForPoint(juce::jmax(0, p - 1));
        const float hi = frequencyForPoint(juce::jmin(kNumPoints - 1, p + 1));

        const float centre = frequencyForPoint(p);
        const float loEdge = std::sqrt(lo * centre);      // geometric midpoints
        const float hiEdge = std::sqrt(centre * hi);

        int b0 = static_cast<int>(std::floor(loEdge / binWidth));
        int b1 = static_cast<int>(std::ceil (hiEdge / binWidth));

        b0 = juce::jlimit(1, numBins - 1, b0);            // skip DC
        b1 = juce::jlimit(b0 + 1, numBins, b1);           // always at least one bin

        binStart[static_cast<size_t>(p)] = b0;
        binEnd  [static_cast<size_t>(p)] = b1;
    }
}

void MonitorSpectrum::pushInterleavedStereo(const float* samples, int numFrames)
{
    if (samples == nullptr || numFrames <= 0)
        return;

    for (int i = 0; i < numFrames; ++i)
    {
        const float mono = 0.5f * (samples[2 * i] + samples[2 * i + 1]);
        inputRing[static_cast<size_t>(writePos)] = mono;
        writePos = (writePos + 1) % kFftSize;
    }
}

void MonitorSpectrum::update(float smoothing)
{
    for (int i = 0; i < kFftSize; ++i)
        fftData[static_cast<size_t>(i)] = inputRing[static_cast<size_t>((writePos + i) % kFftSize)];

    std::fill(fftData.begin() + kFftSize, fftData.end(), 0.0f);

    window.multiplyWithWindowingTable(fftData.data(), static_cast<size_t>(kFftSize));
    fft.performFrequencyOnlyForwardTransform(fftData.data());

    const float norm = 2.0f / static_cast<float>(kFftSize);

    const float attack = juce::jlimit(0.0f, 1.0f, (1.0f - smoothing) / 0.82f);
    const float release = kRelease * (1.0f - smoothing);
    for (int p = 0; p < kNumPoints; ++p)
    {
        float peak = 0.0f;
        for (int b = binStart[static_cast<size_t>(p)]; b < binEnd[static_cast<size_t>(p)]; ++b)
            peak = juce::jmax(peak, fftData[static_cast<size_t>(b)]);

        const float db = juce::jmax(kFloorDb,
                                    juce::Decibels::gainToDecibels(peak * norm, kFloorDb));

        float& target = smoothedDb[static_cast<size_t>(p)];
        const float coeff = db > target ? attack : release;
        target += coeff * (db - target);

        float& held = peakDb[static_cast<size_t>(p)];
        held = db > held ? db : juce::jmax(kFloorDb, held - kPeakDecayDb);
    }
}

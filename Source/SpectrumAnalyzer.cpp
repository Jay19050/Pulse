#include "SpectrumAnalyzer.h"

SpectrumAnalyzer::SpectrumAnalyzer()
{
    fast.fill(0.0f);
    slow.fill(0.0f);
    peakHold.fill(0.0f);

    for (int i = 0; i < spectrumPoints; ++i)
    {
        publishedFast[(size_t) i].store(0.0f, std::memory_order_relaxed);
        publishedSlow[(size_t) i].store(0.0f, std::memory_order_relaxed);
        publishedPeak[(size_t) i].store(0.0f, std::memory_order_relaxed);
    }
}

void SpectrumAnalyzer::prepare(double newSampleRate)
{
    // Audio may start before AudioEngine::start() returns. Queue preparation
    // so the capture thread applies it to its own mutable FFT state.
    requestedSampleRate.store(newSampleRate > 0.0 ? newSampleRate : 48000.0,
                              std::memory_order_relaxed);
    prepareRequested.store(true, std::memory_order_release);
}

void SpectrumAnalyzer::applyPendingCommands()
{
    if (prepareRequested.exchange(false, std::memory_order_acq_rel))
    {
        sampleRate = requestedSampleRate.load(std::memory_order_relaxed);
        fifoIndex = 0;
        fifo.fill(0.0f);
        fftData.fill(0.0f);
        fast.fill(0.0f);
        slow.fill(0.0f);
        peakHold.fill(0.0f);
        currentLevel = 0.0f;
        active = false;
        rebuildFrequencyMapping();
        publishSnapshot();
    }

    if (clearPeakRequested.exchange(false, std::memory_order_acq_rel))
    {
        peakHold.fill(0.0f);
        for (auto& value : publishedPeak)
            value.store(0.0f, std::memory_order_relaxed);
    }
}

void SpectrumAnalyzer::rebuildFrequencyMapping()
{
    // Exactly the mapping processBlock() used to compute inline, every
    // point, every block - moved here so it runs once per prepare() call
    // (startup or a device/sample-rate change) instead of ~47 times/sec on
    // the audio thread.
    for (int p = 0; p < spectrumPoints; ++p)
    {
        const float t = static_cast<float>(p) / static_cast<float>(spectrumPoints - 1);

        const float minHz = 20.0f;
        const float maxHz = static_cast<float>(sampleRate * 0.5);

        // Balanced frequency distribution.
        const float shapedT = std::pow(t, 0.72f);
        const float hz = minHz * std::pow(maxHz / minHz, shapedT);

        const float bin = hz * static_cast<float>(fftSize) / static_cast<float>(sampleRate);

        const int i0 = juce::jlimit(1, fftSize / 2 - 2, static_cast<int>(bin));
        const float frac = juce::jlimit(0.0f, 1.0f, bin - static_cast<float>(i0));

        binIndex0[(size_t) p] = i0;
        binFrac[(size_t) p] = frac;
    }
}

void SpectrumAnalyzer::pushStereo(const float* left,
                                  const float* right,
                                  int numSamples)
{
    if (left == nullptr || numSamples <= 0)
        return;

    applyPendingCommands();

    for (int i = 0; i < numSamples; ++i)
    {
        const float l = left[i];
        const float r = right != nullptr ? right[i] : l;

        // Stereo -> mono for spectrum analysis.
        const float mono = 0.5f * (l + r);

        fifo[(size_t) fifoIndex++] = mono;

        if (fifoIndex >= fftSize)
        {
            processBlock();

            // -------------------------------------------------
            // 50% overlapping FFT.
            //
            // Keep the newest half of the previous FFT and
            // collect another half before calculating again.
            //
            // This keeps 2048-point frequency resolution while
            // making the visualizer considerably more responsive.
            // -------------------------------------------------

            constexpr int overlap = fftSize / 2;

            std::copy(fifo.begin() + overlap, fifo.end(), fifo.begin());

            fifoIndex = overlap;
        }
    }
}

void SpectrumAnalyzer::processBlock()
{
    // Copy audio into FFT buffer.
    std::copy(fifo.begin(), fifo.end(), fftData.begin());
    std::fill(fftData.begin() + fftSize, fftData.end(), 0.0f);

    // Hann window.
    window.multiplyWithWindowingTable(fftData.data(), fftSize);

    // Perform FFT.
    fft.performRealOnlyForwardTransform(fftData.data());

    // ---------------------------------------------------------
    // Overall signal level.
    // ---------------------------------------------------------

    float sumSquares = 0.0f;

    for (const auto sample : fifo)
        sumSquares += sample * sample;

    const float rms = std::sqrt(sumSquares / static_cast<float>(fftSize));

    currentLevel = juce::jlimit(0.0f, 1.0f, rms * 5.0f);
    active = currentLevel > 0.0005f;

    // ---------------------------------------------------------
    // Log-frequency spectrum.
    // ---------------------------------------------------------

    for (int p = 0; p < spectrumPoints; ++p)
    {
        const int i0 = binIndex0[(size_t) p];
        const int i1 = i0 + 1;
        const float frac = binFrac[(size_t) p];

        // First FFT bin.
        const float real0 = fftData[2 * i0];
        const float imag0 = fftData[2 * i0 + 1];
        const float mag0 = std::sqrt(real0 * real0 + imag0 * imag0);

        // Second FFT bin.
        const float real1 = fftData[2 * i1];
        const float imag1 = fftData[2 * i1 + 1];
        const float mag1 = std::sqrt(real1 * real1 + imag1 * imag1);

        // Interpolate between FFT bins.
        const float magnitude = mag0 + (mag1 - mag0) * frac;

        // Normalize FFT magnitude.
        const float normalizedMagnitude = magnitude * (2.0f / static_cast<float>(fftSize));

        // Convert magnitude to dB.
        const float db = 20.0f * std::log10(juce::jmax(normalizedMagnitude, 1.0e-6f));

        // Useful dynamic range mapped to 0..1.
        const float normalized = juce::jlimit(0.0f, 1.0f, (db + 70.0f) / 55.0f);

        // -----------------------------------------------------
        // Fast live spectrum.
        //
        // Slightly slower decay compensates for updating twice
        // as frequently now that the FFT overlaps 50%.
        // -----------------------------------------------------

        fast[(size_t) p] = juce::jmax(normalized, fast[(size_t) p] * 0.70f);
        fast[(size_t) p] *= 0.992f;

        // -----------------------------------------------------
        // Peak hold: instant attack, slow decay - the classic
        // "loudest thing that happened recently" ceiling trace.
        // -----------------------------------------------------

        peakHold[(size_t) p] = juce::jmax(peakHold[(size_t) p] * 0.996f, fast[(size_t) p]);

        // -----------------------------------------------------
        // Slow reference trace.
        // -----------------------------------------------------

        slow[(size_t) p] += (fast[(size_t) p] - slow[(size_t) p]) * 0.055f;
    }

    publishSnapshot();
}

void SpectrumAnalyzer::publishSnapshot() noexcept
{
    for (int i = 0; i < spectrumPoints; ++i)
    {
        publishedFast[(size_t) i].store(fast[(size_t) i], std::memory_order_relaxed);
        publishedSlow[(size_t) i].store(slow[(size_t) i], std::memory_order_relaxed);
        publishedPeak[(size_t) i].store(peakHold[(size_t) i], std::memory_order_relaxed);
    }

    publishedLevel.store(currentLevel, std::memory_order_relaxed);
    publishedActive.store(active, std::memory_order_relaxed);
}

SpectrumAnalyzer::Snapshot SpectrumAnalyzer::getSnapshot() const
{

    Snapshot snapshot;

    for (int i = 0; i < spectrumPoints; ++i)
    {
        snapshot.fast[(size_t) i] = publishedFast[(size_t) i].load(std::memory_order_relaxed);
        snapshot.slow[(size_t) i] = publishedSlow[(size_t) i].load(std::memory_order_relaxed);
        snapshot.peak[(size_t) i] = publishedPeak[(size_t) i].load(std::memory_order_relaxed);
    }

    snapshot.level = publishedLevel.load(std::memory_order_relaxed);
    snapshot.active = publishedActive.load(std::memory_order_relaxed);

    return snapshot;
}

void SpectrumAnalyzer::resetPeakHold()
{
    clearPeakRequested.store(true, std::memory_order_release);
}

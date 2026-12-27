#include "SpectrumScale.h"
#include "MonitorFrames.h"
#include "FxVisualizer/MonitorSpectrum.h"
#include "FxVisualizer/SpectralSmoothing.h"
#include <JuceHeader.h>
#if JUCE_WINDOWS
#include "Platform/Windows/AudioBufferPolicy.h"
#endif
#include "SpectrumAnalyzer.h"
#include "WaveformBuffer.h"

#include <array>
#include <atomic>
#include <cmath>
#include <iostream>
#include <thread>
#include <vector>

namespace
{
    int failures = 0;

    void check(bool condition, const char* message)
    {
        if (!condition)
        {
            std::cerr << "FAIL: " << message << '\n';
            ++failures;
        }
    }

#if JUCE_WINDOWS
    void testBufferFallbackPolicy()
    {
        REFERENCE_TIME selected = 0;
        int calls = 0;

        auto result = PulseAudioPolicy::initializeLoopbackWithFallback(
            [&](REFERENCE_TIME duration) -> HRESULT
            {
                ++calls;
                return duration == PulseAudioPolicy::preferredLoopbackBufferDuration
                     ? S_OK : E_FAIL;
            }, selected);

        check(SUCCEEDED(result), "10ms capture attempt succeeds");
        check(calls == 1, "20ms fallback is skipped when 10ms succeeds");
        check(selected == PulseAudioPolicy::preferredLoopbackBufferDuration,
              "preferred duration is reported when it succeeds");

        calls = 0;
        result = PulseAudioPolicy::initializeLoopbackWithFallback(
            [&](REFERENCE_TIME duration) -> HRESULT
            {
                ++calls;
                return duration == PulseAudioPolicy::fallbackLoopbackBufferDuration
                     ? S_OK : E_FAIL;
            }, selected);

        check(SUCCEEDED(result), "20ms fallback succeeds after 10ms failure");
        check(calls == 2, "fallback is attempted exactly once");
        check(selected == PulseAudioPolicy::fallbackLoopbackBufferDuration,
              "fallback duration is reported when used");

        calls = 0;
        result = PulseAudioPolicy::initializeLoopbackWithFallback(
            [&](REFERENCE_TIME) -> HRESULT
            {
                ++calls;
                return E_FAIL;
            }, selected);

        check(FAILED(result), "failure is returned when both attempts fail");
        check(calls == 2, "both configured durations are attempted");
        check(selected == 0, "no duration is reported when both attempts fail");
    }

#endif

    void testWaveformBufferOrderingAndClear()
    {
        WaveformBuffer buffer;
        const std::array<float, 3> left { 0.6f, -0.2f, 2.0f };
        const std::array<float, 3> right { 0.2f, 0.4f, 2.0f };
        buffer.push(left.data(), right.data(), static_cast<int>(left.size()));

        std::vector<float> recent;
        buffer.getRecent(3, recent);
        check(recent.size() == 3, "waveform returns requested recent sample count");
        check(recent.size() == 3 && std::abs(recent[0] - 0.4f) < 1.0e-6f,
              "waveform averages the stereo channels");
        check(recent.size() == 3 && std::abs(recent[1] - 0.1f) < 1.0e-6f
              && recent[2] == 1.0f,
              "waveform returns samples oldest first");

        buffer.clear();
        buffer.getRecent(32, recent);
        check(recent.empty(), "clear makes the waveform history empty");

        const std::array<float, 2> mono { -0.25f, 0.75f };
        buffer.push(mono.data(), nullptr, static_cast<int>(mono.size()));
        buffer.getRecent(2, recent);
        check(recent.size() == 2 && recent[0] == mono[0] && recent[1] == mono[1],
              "waveform accepts mono input after clear");
    }

    void testWaveformBufferWraparound()
    {
        WaveformBuffer buffer;
        std::vector<float> input(static_cast<size_t>(WaveformBuffer::capacity) + 3, -0.5f);
        input[input.size() - 3] = 0.25f;
        input[input.size() - 2] = 0.5f;
        input[input.size() - 1] = 0.75f;
        buffer.push(input.data(), nullptr, static_cast<int>(input.size()));

        std::vector<float> recent;
        buffer.getRecent(5, recent);
        check(recent.size() == 5, "waveform returns wrapped samples");
        check(recent.size() == 5 && recent[0] == -0.5f && recent[1] == -0.5f
              && recent[2] == 0.25f && recent[3] == 0.5f && recent[4] == 0.75f,
              "waveform preserves chronological order across ring wraparound");
    }

    void testWaveformConcurrentReadWrite()
    {
        WaveformBuffer buffer;
        std::atomic<bool> finished { false };
        std::thread producer([&]
        {
            std::array<float, 128> block {};
            for (int batch = 0; batch < 1000; ++batch)
            {
                block.fill(batch % 2 == 0 ? -0.75f : 0.75f);
                buffer.push(block.data(), nullptr, static_cast<int>(block.size()));
            }
            finished.store(true, std::memory_order_release);
        });

        std::vector<float> recent;
        do
        {
            buffer.getRecent(128, recent);
            for (float sample : recent)
                check(std::isfinite(sample) && sample >= -1.0f && sample <= 1.0f,
                      "concurrent waveform reads remain finite and bounded");
        }
        while (!finished.load(std::memory_order_acquire));

        producer.join();
    }

    void testMonitor()
    {
        MonitorFrames frames;
        PreviewEq eq;
        eq.prepare(48000);
        std::array<float, 1024> left {}, right {};
        for (size_t i = 0; i < left.size(); ++i)
            left[i] = 0.1f * std::sin(juce::MathConstants<float>::twoPi * float(i) / 48.0f);
        frames.push(left.data(), right.data(), 240);
        frames.push(left.data() + 240, right.data() + 240, 784);
        frames.drain(true);
        eq.process(frames);
        check(frames.count == 1024 && frames.output == frames.input, "flat preview passes every pair unchanged");
        eq.setGain(5, 6);
        eq.process(frames);
        check(std::abs(frames.output[2 * 972] - 0.1995f) < 0.001f && std::abs(frames.output[2 * 972 + 1]) < 1e-8f,
              "1 kHz boost changes only the active channel");
        check(std::abs(frames.input[2 * 972] - 0.1f) < 0.0001f, "preview leaves input untouched");
        frames.drain(true);
        check(frames.count == 0, "meter samples consumed once");
        frames.push(left.data(), right.data(), 240);
        frames.drain(false);
        check(frames.count == 0, "disconnect drops stale pairs");

        MonitorSpectrum graph;
        graph.setSampleRate(48000);
        for (size_t i = 0; i < MonitorSpectrum::kFftSize; ++i)
            frames.input[2*i] = frames.input[2*i+1] = left[static_cast<size_t>(i % 48)];
        graph.pushInterleavedStereo(frames.input.data(), MonitorSpectrum::kFftSize);
        graph.update();
        const auto& peaks = graph.getPeakDb();
        const int bin = int(std::max_element(peaks.begin(), peaks.end()) - peaks.begin());
        check(std::abs(MonitorSpectrum::frequencyForPoint(bin) - 1000) < 30, "reference spectrum locates 1 kHz");
        graph.resetPeaks();
        check(peaks == graph.getMagnitudesDb(), "peak reset follows current trace");
        graph.setSampleRate(44100);
        graph.update();
        check(juce::approximatelyEqual(*std::max_element(peaks.begin(), peaks.end()), -90.0f), "device changes clear FFT history");
        check(std::abs(smoothDb({0, -90}, 4)[0] + 3.01f) < 0.01f, "smoothing averages power");
    }

    void testMonitorResponse()
    {
        for (int rate : { 44100, 48000 })
        {
            MonitorSpectrum spectrum;
            spectrum.setSampleRate(rate);
            const auto& db = spectrum.getMagnitudesDb();
            const int frames = rate / 60;
            std::vector<float> block(static_cast<size_t>(frames * 2));
            for (size_t i = 0; i < block.size(); ++i)
                block[i] = 0.2f * std::sin(juce::MathConstants<float>::twoPi * 440.0f
                                         * static_cast<float>(i / 2) / static_cast<float>(rate));
            spectrum.pushInterleavedStereo(block.data(), frames);
            spectrum.update();
            check(*std::max_element(db.begin(), db.end()) > -32.0f,
                  "a new tone is visible on the first display frame");
            std::fill(block.begin(), block.end(), 0.0f);
            for (int tick = 0; tick < 5; ++tick)
            {
                spectrum.pushInterleavedStereo(block.data(), frames);
                spectrum.update();
            }
            check(*std::max_element(db.begin(), db.end()) < -65.0f,
                  "a short tone releases before the next beat");
        }
    }

    void testPromptSpectrumAttack()
    {
        SpectrumAnalyzer analyzer;
        std::array<float, 256> tone {};
        for (size_t i = 0; i < tone.size(); ++i)
            tone[i] = 0.3f * std::sin(juce::MathConstants<float>::twoPi * float(i) / 48.0f);
        analyzer.pushStereo(tone.data(), nullptr, static_cast<int>(tone.size()));
        auto snapshot = analyzer.getSnapshot();
        check(snapshot.active && *std::max_element(snapshot.fast.begin(), snapshot.fast.end()) > 0.1f,
              "a strong onset is visible after the first 256 samples");
    }

    void testSpectrumFrequencyScale()
    {
        for (double rate : { 44100.0, 48000.0 })
        {
            for (float hz : { 440.0f, 880.0f })
            {
                SpectrumAnalyzer analyzer;
                analyzer.prepare(rate);
                std::array<float, SpectrumAnalyzer::fftSize> tone {};
                for (size_t i = 0; i < tone.size(); ++i)
                    tone[i] = static_cast<float>(0.05 * std::sin(juce::MathConstants<double>::twoPi
                                             * hz * static_cast<double>(i) / rate));
                analyzer.pushStereo(tone.data(), nullptr, static_cast<int>(tone.size()));
                const auto snapshot = analyzer.getSnapshot();
                const auto& trace = snapshot.fast;
                const auto peak = std::max_element(trace.begin(), trace.end()) - trace.begin();
                const float x = static_cast<float>(peak) / (SpectrumAnalyzer::spectrumPoints - 1);
                check(std::abs(SpectrumScale::frequency(x, rate) - hz) < rate / SpectrumAnalyzer::fftSize,
                      "hover frequency agrees with the input within one FFT bin");
                check(std::abs(SpectrumScale::position(hz, rate) - x) < 0.01f,
                      "grid marker lies within one percent of the plotted peak");
            }
        }
    }

    void testSpectrumAnalyzerAndPeakReset()
    {
        SpectrumAnalyzer analyzer;
        analyzer.prepare(48000.0);

        std::array<float, SpectrumAnalyzer::fftSize> silence {};
        analyzer.pushStereo(silence.data(), nullptr, static_cast<int>(silence.size()));
        auto snapshot = analyzer.getSnapshot();
        check(!snapshot.active, "silence leaves the analyzer inactive");
        check(snapshot.level == 0.0f, "silence reports a zero level");

        std::vector<float> tone(static_cast<size_t>(SpectrumAnalyzer::fftSize) * 8);
        constexpr double sampleRate = 48000.0;
        constexpr double frequency = 440.0;
        for (size_t i = 0; i < tone.size(); ++i)
            tone[i] = static_cast<float>(0.5 * std::sin(juce::MathConstants<double>::twoPi
                                    * frequency * static_cast<double>(i) / sampleRate));

        analyzer.pushStereo(tone.data(), nullptr, static_cast<int>(tone.size()));
        snapshot = analyzer.getSnapshot();

        check(snapshot.active, "a tone marks the analyzer active");
        check(snapshot.level > 0.0f, "a tone produces a positive level");
        bool hasSpectrumEnergy = false;
        bool finiteSnapshot = std::isfinite(snapshot.level);
        for (size_t i = 0; i < snapshot.fast.size(); ++i)
        {
            hasSpectrumEnergy = hasSpectrumEnergy || snapshot.fast[i] > 0.0f;
            finiteSnapshot = finiteSnapshot && std::isfinite(snapshot.fast[i])
                                            && std::isfinite(snapshot.slow[i])
                                            && std::isfinite(snapshot.peak[i]);
        }
        check(hasSpectrumEnergy, "a tone produces spectrum energy");
        check(finiteSnapshot, "spectrum snapshot contains only finite values");

        analyzer.resetPeakHold();
        const float nextSample = 0.0f;
        analyzer.pushStereo(&nextSample, nullptr, 1);
        snapshot = analyzer.getSnapshot();
        bool peaksCleared = true;
        for (float peak : snapshot.peak)
            peaksCleared = peaksCleared && peak == 0.0f;
        check(peaksCleared, "peak reset is applied on the capture thread");
    }

    void testSpectrumConcurrentSnapshotRead()
    {
        SpectrumAnalyzer analyzer;
        analyzer.prepare(48000.0);
        std::atomic<bool> finished { false };
        std::thread producer([&]
        {
            std::array<float, 256> tone {};
            size_t offset = 0;
            for (int batch = 0; batch < 400; ++batch)
            {
                for (size_t i = 0; i < tone.size(); ++i)
                    tone[i] = static_cast<float>(0.4 * std::sin(juce::MathConstants<double>::twoPi
                                             * 220.0 * static_cast<double>(offset + i) / 48000.0));
                analyzer.pushStereo(tone.data(), nullptr, static_cast<int>(tone.size()));
                offset += tone.size();
            }
            finished.store(true, std::memory_order_release);
        });

        do
        {
            const auto snapshot = analyzer.getSnapshot();
            check(std::isfinite(snapshot.level), "concurrent spectrum level remains finite");
            for (size_t i = 0; i < snapshot.fast.size(); ++i)
                check(std::isfinite(snapshot.fast[i]) && std::isfinite(snapshot.slow[i])
                      && std::isfinite(snapshot.peak[i]),
                      "concurrent spectrum snapshot remains finite");
        }
        while (!finished.load(std::memory_order_acquire));

        producer.join();
    }
}

int main()
{
#if JUCE_WINDOWS
    testBufferFallbackPolicy();
#endif
    testWaveformBufferOrderingAndClear();
    testWaveformBufferWraparound();
    testWaveformConcurrentReadWrite();
    testMonitor();
    testMonitorResponse();
    testPromptSpectrumAttack();
    testSpectrumFrequencyScale();
    testSpectrumAnalyzerAndPeakReset();
    testSpectrumConcurrentSnapshotRead();

    if (failures != 0)
    {
        std::cerr << failures << " core test(s) failed\n";
        return 1;
    }

    std::cout << "All Pulse core tests passed\n";
    return 0;
}

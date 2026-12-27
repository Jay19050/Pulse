#include "AudioEngine.h"
#include "MonitorCapture.h"

AudioEngine::AudioEngine() = default;
AudioEngine::~AudioEngine()
{
    stop();
}

bool AudioEngine::start()
{
    stop();
    setLastError({});
    setDeviceName({});
    stopRequested.store(false);
    starting.store(true);

    // One worker owns the entire libpulse session. The first delivered block
    // publishes the negotiated format before the UI can observe running=true.
    captureThread = std::thread([this, id = getOutputDeviceId().toStdString()]
    {
        const auto error = PulseLinux::captureMonitor(id, stopRequested,
            [this, &id](const PulseLinux::Sink& sink, unsigned rate, const float* left,
                   const float* right, int frames)
            {
                const bool first = starting.load();
                if (first)
                {
                    if (!id.empty() && id != sink.id)
                        setOutputDeviceId({}); // The selected sink vanished. We opened the default.
                    sampleRate.store(rate);
                    numInputChannels.store(2);
                    setDeviceName(juce::String::fromUTF8(sink.description.c_str()));
                }
                if (blockCallback)
                {
                    const float* channels[] = { left, right };
                    blockCallback(channels, 2, frames, rate);
                }
                if (first)
                {
                    running.store(true);
                    starting.store(false);
                }
            });
        if (!stopRequested.load())
            setLastError(juce::String::fromUTF8(error.c_str()));
        running.store(false);
        starting.store(false);
        numInputChannels.store(0);
    });
    return true;
}

void AudioEngine::stop()
{
    stopRequested.store(true);
    if (captureThread.joinable())
        captureThread.join();
}

std::vector<AudioEngine::DeviceInfo> AudioEngine::enumerateOutputDevices()
{
    std::vector<DeviceInfo> devices;
    for (const auto& sink : PulseLinux::discoverOutputs())
    {
        if (!sink.monitor.empty())
            devices.push_back({ juce::String::fromUTF8(sink.id.c_str()),
                                juce::String::fromUTF8(sink.description.c_str()),
                                sink.isDefault });
    }
    return devices;
}

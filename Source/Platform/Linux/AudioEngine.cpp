#include "AudioEngine.h"
#include "OutputMonitor.h"

// Discovery is available before playback capture is implemented.
AudioEngine::AudioEngine() = default;
AudioEngine::~AudioEngine() = default;

bool AudioEngine::start()
{
    setLastError("Linux preview - audio capture unavailable");
    return false;
}

void AudioEngine::stop()
{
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

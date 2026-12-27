#include "AudioEngine.h"

// The first Linux build exercises the UI without opening any audio device.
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
    return {};
}

#include "AudioEngine.h"

void AudioEngine::setLastError(juce::String message)
{
    const juce::ScopedLock lock(callbackLock);
    lastError = std::move(message);
}

void AudioEngine::setDeviceName(juce::String name)
{
    const juce::ScopedLock lock(callbackLock);
    deviceName = std::move(name);
}

juce::String AudioEngine::getDeviceName() const
{
    const juce::ScopedLock lock(callbackLock);
    return deviceName;
}

juce::String AudioEngine::getLastError() const
{
    const juce::ScopedLock lock(callbackLock);
    return lastError;
}

void AudioEngine::setBlockCallback(BlockCallback callback)
{
    // Not lock-protected - see the header's contract comment. This must
    // only ever be called before start().
    blockCallback = std::move(callback);
}

void AudioEngine::setOutputDeviceId(const juce::String& id)
{
    const juce::ScopedLock lock(callbackLock);
    requestedDeviceId = id;
}

juce::String AudioEngine::getOutputDeviceId() const
{
    const juce::ScopedLock lock(callbackLock);
    return requestedDeviceId;
}

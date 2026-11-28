#pragma once

#include <audioclient.h>

namespace PulseAudioPolicy
{
    inline constexpr REFERENCE_TIME preferredLoopbackBufferDuration = 100000; // 10 ms
    inline constexpr REFERENCE_TIME fallbackLoopbackBufferDuration = 200000; // 20 ms

    // The callback must create a fresh IAudioClient for each attempt because
    // WASAPI clients should not be reinitialized after a failed Initialize().
    template <typename Initialize>
    HRESULT initializeLoopbackWithFallback(Initialize&& initialize,
                                           REFERENCE_TIME& selectedDuration)
    {
        auto result = initialize(preferredLoopbackBufferDuration);
        if (SUCCEEDED(result))
        {
            selectedDuration = preferredLoopbackBufferDuration;
            return result;
        }

        result = initialize(fallbackLoopbackBufferDuration);
        if (SUCCEEDED(result))
        {
            selectedDuration = fallbackLoopbackBufferDuration;
            return result;
        }

        selectedDuration = 0;
        return result;
    }
}

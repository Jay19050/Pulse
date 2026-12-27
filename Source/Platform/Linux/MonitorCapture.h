#pragma once

#include "OutputMonitor.h"
#include <functional>

namespace PulseLinux
{
    using Consumer = std::function<void(const Sink&, unsigned, const float*, const float*, int)>;

    // Runs on the owning worker until stopped or disconnected. Returns an error
    // message on failure. Channel pointers are valid only during the callback.
    std::string captureMonitor(const std::string& requestedId, const std::atomic<bool>& stop,
                               const Consumer& consume);
}

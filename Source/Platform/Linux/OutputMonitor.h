#pragma once

#include <atomic>
#include <optional>
#include <string>
#include <vector>

namespace PulseLinux
{
    struct Sink
    {
        std::string id;
        std::string description;
        std::string monitor;
        bool isDefault;
        unsigned rate = 0;
    };

    // Run on a worker. No recording stream is opened.
    std::vector<Sink> discoverOutputs(const std::atomic<bool>* stop = nullptr);
    std::optional<std::string> resolveMonitor(const std::vector<Sink>& sinks,
                                              const std::string& requestedId);
}

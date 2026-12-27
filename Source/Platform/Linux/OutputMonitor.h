#pragma once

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
    };

    // Run on a worker. No recording stream is opened.
    std::vector<Sink> discoverOutputs();
    std::optional<std::string> resolveMonitor(const std::vector<Sink>& sinks,
                                              const std::string& requestedId);
}

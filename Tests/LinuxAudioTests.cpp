#include "OutputMonitor.h"
#include <iostream>

int main(int argc, char** argv)
{
    using namespace PulseLinux;
    if (argc == 2 && std::string(argv[1]) == "--list")
    {
        for (const auto& sink : discoverOutputs())
            std::cout << sink.id << '\t' << sink.description << '\t'
                      << sink.monitor << '\t' << sink.isDefault << '\n';
        return 0;
    }

    if (argc == 2 && std::string(argv[1]) == "--expect-no-server")
        return discoverOutputs().empty() ? 0 : 1;

    int failures = 0;
    auto check = [&](bool ok, const char* message)
    {
        if (!ok)
        {
            std::cerr << message << '\n';
            ++failures;
        }
    };

    const std::vector<Sink> sinks {
        { "a", "Speakers", "custom-monitor", false },
        { "b", "Speakers", "b.monitor", true },
        { "c", "HDMI", "", false }
    };
    check(resolveMonitor(sinks, "a") == "custom-monitor", "IDs disambiguate duplicate names");
    check(resolveMonitor(sinks, "") == "b.monitor", "default monitor");
    check(resolveMonitor(sinks, "gone") == "b.monitor", "missing sink falls back to default");
    check(!resolveMonitor(sinks, "c"), "never substitute a missing monitor");
    check(!resolveMonitor({}, ""), "no sinks on microphone-only server");
    check(!resolveMonitor({sinks.front()}, ""), "no implicit first sink");
    check(!resolveMonitor({sinks.front()}, "gone"), "no fallback without a default");
    check(!resolveMonitor({{"a", "A", "", true}}, ""), "unavailable default");
    return failures == 0 ? 0 : 1;
}

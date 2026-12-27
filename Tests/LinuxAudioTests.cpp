#include "OutputMonitor.h"
#include "StereoBlocks.h"
#include "MonitorCapture.h"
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
    {
        std::atomic<bool> stop { false };
        bool delivered = false;
        const auto error = captureMonitor("", stop, [&](const Sink&, unsigned, const float*, const float*, int)
        {
            delivered = true;
            stop = true;
        });
        return discoverOutputs().empty() && !delivered && !error.empty() ? 0 : 1;
    }

    int failures = 0;
    auto check = [&](bool ok, const char* message)
    {
        if (!ok)
        {
            std::cerr << message << '\n';
            ++failures;
        }
    };

    StereoBlocks stereo;
    std::vector<float> data(2 * 4103);
    for (size_t i = 0; i < data.size(); ++i)
        data[i] = static_cast<float>(i % 17) / 17.0f;
    data[0] = data[3] = 1;
    data[1] = data[2] = 0;
    size_t offset = 0;
    auto verify = [&](const float* left, const float* right, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            check(left[i] == data.at(offset), "left channel order");
            check(right[i] == data.at(offset + 1), "right channel order");
            offset += 2;
        }
    };
    check(stereo.deliver(data.data(), data.size() * sizeof(float), verify), "large packet");
    check(offset == data.size(), "no lost frames");
    check(!stereo.deliver(data.data(), 7, verify), "reject partial frames");
    int silence = 0;
    stereo.deliver(nullptr, 16, [&](const float* l, const float* r, int count)
    {
        for (int i = 0; i < count; ++i)
            check(l[i] == 0 && r[i] == 0, "hole clears both channels");
        silence += count;
    });
    check(silence == 2, "hole preserves timing");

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

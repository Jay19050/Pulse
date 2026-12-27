#include "MonitorCapture.h"
#include "StereoBlocks.h"
#include <pulse/pulseaudio.h>
#include <poll.h>
#include <chrono>
#include <memory>

namespace PulseLinux
{
    namespace
    {
        // Keep stop() responsive even if the server stops sending packets.
        int boundedPoll(pollfd* fds, unsigned long count, int timeout, void*)
        {
            return poll(fds, count, timeout < 0 ? 20 : std::min(timeout, 20));
        }

        void closeContext(pa_context* context)
        {
            pa_context_disconnect(context);
            pa_context_unref(context);
        }

        void closeStream(pa_stream* stream)
        {
            pa_stream_disconnect(stream);
            pa_stream_unref(stream);
        }
    }

    std::string captureMonitor(const std::string& requestedId, const std::atomic<bool>& stop,
                               const Consumer& consume)
    {
        using namespace std::chrono_literals;
        using Clock = std::chrono::steady_clock;
        const auto sinks = discoverOutputs(&stop);
        if (stop.load())
            return {};
        const auto monitor = resolveMonitor(sinks, requestedId);
        if (!monitor)
            return "No output monitor available";
        const auto sink = std::find_if(sinks.begin(), sinks.end(),
            [&](const Sink& s) { return s.monitor == *monitor; });
        if (sink == sinks.end() || !pa_sample_rate_valid(sink->rate))
            return "Invalid output format";

        std::unique_ptr<pa_mainloop, decltype(&pa_mainloop_free)> loop(pa_mainloop_new(), pa_mainloop_free);
        if (!loop)
            return "Cannot create audio loop";
        pa_mainloop_set_poll_func(loop.get(), boundedPoll, nullptr);
        std::unique_ptr<pa_context, decltype(&closeContext)> context(
            pa_context_new(pa_mainloop_get_api(loop.get()), "Pulse Visualizer"), closeContext);
        if (!context || pa_context_connect(context.get(), nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) < 0)
            return "Audio server unavailable";

        const auto deadline = Clock::now() + 2s;
        auto iterate = [&] { return pa_mainloop_iterate(loop.get(), 1, nullptr) >= 0; };
        while (pa_context_get_state(context.get()) != PA_CONTEXT_READY)
        {
            if (stop.load())
                return {};
            if (!PA_CONTEXT_IS_GOOD(pa_context_get_state(context.get())) || Clock::now() >= deadline || !iterate())
                return "Cannot connect to audio server";
        }

        const pa_sample_spec format { PA_SAMPLE_FLOAT32NE, sink->rate, 2 };
        pa_channel_map map;
        pa_channel_map_init_stereo(&map);
        std::unique_ptr<pa_stream, decltype(&closeStream)> stream(
            pa_stream_new(context.get(), "Playback monitor", &format, &map), closeStream);
        constexpr auto automatic = UINT32_MAX;
        const auto fragment = static_cast<uint32_t>(pa_usec_to_bytes(5000, &format));
        const pa_buffer_attr buffer { automatic, automatic, automatic, automatic, fragment };
        const auto flags = static_cast<pa_stream_flags_t>(PA_STREAM_DONT_MOVE | PA_STREAM_ADJUST_LATENCY);
        if (!stream || pa_stream_connect_record(stream.get(), monitor->c_str(), &buffer, flags) < 0)
            return "Cannot open output monitor";
        auto* input = stream.get();
        while (pa_stream_get_state(input) != PA_STREAM_READY)
        {
            if (stop.load())
                return {};
            if (!PA_STREAM_IS_GOOD(pa_stream_get_state(input)) || Clock::now() >= deadline || !iterate())
                return "Output monitor unavailable";
        }

        const auto* actual = pa_stream_get_sample_spec(input);
        if (!actual || actual->channels != 2 || actual->format != PA_SAMPLE_FLOAT32NE)
            return "Unsupported monitor format";
        const auto rate = actual->rate;
        StereoBlocks blocks;
        auto deliver = [&](const float* l, const float* r, int frames)
        {
            consume(*sink, rate, l, r, frames);
        };

        auto lastPacket = Clock::now();
        bool idle = false;
        while (!stop.load())
        {
            if (pa_stream_get_state(input) != PA_STREAM_READY)
                return "Output disconnected";
            const auto* source = pa_stream_get_device_name(input);
            if (!source || *monitor != source)
                return "Output monitor changed";

            const auto available = pa_stream_readable_size(input);
            if (available == static_cast<size_t>(-1))
                return "Cannot read output monitor";
            if (available > 0)
            {
                const void* data = nullptr;
                size_t bytes = 0;
                if (pa_stream_peek(input, &data, &bytes) < 0)
                    return "Cannot read monitor packet";
                if (bytes > 0)
                {
                    const bool valid = blocks.deliver(data, bytes, deliver);
                    if (pa_stream_drop(input) < 0 || !valid)
                        return "Invalid monitor packet";
                    lastPacket = Clock::now();
                    idle = false;
                    continue;
                }
            }
            // Some servers suspend the sink instead of continuously sending silence.
            if (!idle && Clock::now() - lastPacket >= 100ms)
            {
                blocks.deliver(nullptr, std::max(4096u, rate / 10) * StereoBlocks::frameBytes, deliver);
                idle = true;
            }
            if (!iterate())
                return "Audio server disconnected";
        }
        return {};
    }
}

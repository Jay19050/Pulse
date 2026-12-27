#include "OutputMonitor.h"
#include <pulse/pulseaudio.h>
#include <chrono>
#include <memory>
#include <thread>

namespace PulseLinux
{
    namespace
    {
        struct Query
        {
            std::string defaultId;
            std::vector<Sink> sinks;
            bool receivedServer = false;
            bool receivedList = false;
        };

        void serverInfo(pa_context*, const pa_server_info* info, void* data)
        {
            if (!info)
                return;
            auto& query = *static_cast<Query*>(data);
            if (info->default_sink_name)
                query.defaultId = info->default_sink_name;
            query.receivedServer = true;
        }

        void sinkInfo(pa_context*, const pa_sink_info* info, int end, void* data)
        {
            auto& query = *static_cast<Query*>(data);
            if (end != 0)
            {
                query.receivedList = end > 0;
                return;
            }

            if (!info || !info->name || !*info->name)
                return;
            query.sinks.push_back({
                info->name,
                info->description && *info->description ? info->description : info->name,
                info->monitor_source_name ? info->monitor_source_name : "",
                false, info->sample_spec.rate
            });
        }
    }

    std::vector<Sink> discoverOutputs(const std::atomic<bool>* stop)
    {
        using namespace std::chrono_literals;
        using Clock = std::chrono::steady_clock;
        const auto deadline = Clock::now() + 2s;
        Query query;
        std::unique_ptr<pa_mainloop, decltype(&pa_mainloop_free)> loop(pa_mainloop_new(), pa_mainloop_free);
        if (!loop)
            return {};
        std::unique_ptr<pa_context, decltype(&pa_context_unref)> context(
            pa_context_new(pa_mainloop_get_api(loop.get()), "Pulse Visualizer"), pa_context_unref);
        if (!context || pa_context_connect(context.get(), nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) < 0)
            return {};

        // Bound the wait even when a server accepts a connection but never replies.
        auto waitFor = [&](auto ready)
        {
            while (!ready())
            {
                if ((stop && stop->load()) || Clock::now() >= deadline
                    || !PA_CONTEXT_IS_GOOD(pa_context_get_state(context.get())))
                    return false;
                const auto events = pa_mainloop_iterate(loop.get(), 0, nullptr);
                if (events < 0)
                    return false;
                if (events == 0)
                    std::this_thread::sleep_for(5ms);
            }
            return true;
        };

        bool complete = false;
        if (waitFor([&] { return pa_context_get_state(context.get()) == PA_CONTEXT_READY; }))
        {
            using Operation = std::unique_ptr<pa_operation, decltype(&pa_operation_unref)>;
            Operation server(pa_context_get_server_info(context.get(), serverInfo, &query), pa_operation_unref);
            Operation list(pa_context_get_sink_info_list(context.get(), sinkInfo, &query), pa_operation_unref);
            complete = server && list && waitFor([&]
            {
                return pa_operation_get_state(server.get()) != PA_OPERATION_RUNNING
                    && pa_operation_get_state(list.get()) != PA_OPERATION_RUNNING;
            });
        }
        pa_context_disconnect(context.get());
        if (!complete || !query.receivedServer || !query.receivedList)
            return {};

        for (auto& sink : query.sinks)
            sink.isDefault = sink.id == query.defaultId;
        return std::move(query.sinks);
    }

    std::optional<std::string> resolveMonitor(const std::vector<Sink>& sinks,
                                              const std::string& requestedId)
    {
        const Sink* selected = nullptr;
        for (const auto& sink : sinks)
        {
            if (!requestedId.empty() && sink.id == requestedId)
            {
                selected = &sink;
                break;
            }
            if (sink.isDefault)
                selected = &sink;
        }
        if (!selected || selected->monitor.empty())
            return std::nullopt;
        return selected->monitor;
    }
}

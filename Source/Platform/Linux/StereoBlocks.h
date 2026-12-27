#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>

namespace PulseLinux
{
    // One instance per capture worker. libpulse holes have a length but no data.
    class StereoBlocks
    {
    public:
        static constexpr size_t frameBytes = 2 * sizeof(float);

        template <typename Consumer>
        bool deliver(const void* data, size_t bytes, Consumer&& consume)
        {
            if (bytes % frameBytes != 0)
                return false;

            auto* src = static_cast<const unsigned char*>(data);
            while (bytes > 0)
            {
                const auto frames = std::min(left.size(), bytes / frameBytes);
                if (src)
                {
                    for (size_t i = 0; i < frames; ++i)
                    {
                        std::memcpy(&left[i], src, sizeof(float));
                        std::memcpy(&right[i], src + sizeof(float), sizeof(float));
                        src += frameBytes;
                    }
                }
                else
                {
                    std::fill_n(left.begin(), frames, 0.0f);
                    std::fill_n(right.begin(), frames, 0.0f);
                }
                consume(left.data(), right.data(), static_cast<int>(frames));
                bytes -= frames * frameBytes;
            }
            return true;
        }

    private:
        std::array<float, 2048> left, right;
    };
}

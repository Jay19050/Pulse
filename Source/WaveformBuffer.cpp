#include "WaveformBuffer.h"

WaveformBuffer::WaveformBuffer()
{
    for (auto& sample : ring)
        sample.store(0.0f, std::memory_order_relaxed);
}

void WaveformBuffer::push(const float* left, const float* right, int numSamples)
{
    if (left == nullptr || numSamples <= 0)
        return;

    if (clearRequested.exchange(false, std::memory_order_acq_rel))
        writeCount = 0;

    for (int i = 0; i < numSamples; ++i)
    {
        const float l = left[i];
        const float r = right != nullptr ? right[i] : l;

        const size_t index = static_cast<size_t>(writeCount % capacity);
        ring[index].store(juce::jlimit(-1.0f, 1.0f, 0.5f * (l + r)),
                          std::memory_order_relaxed);
        ++writeCount;
    }

    publishedWriteCount.store(writeCount, std::memory_order_release);
}

void WaveformBuffer::getRecent(int numSamples, std::vector<float>& out) const
{
    const uint64_t end = publishedWriteCount.load(std::memory_order_acquire);
    const uint64_t count = juce::jmin(static_cast<uint64_t>(juce::jmax(0, numSamples)),
                                      juce::jmin(end, static_cast<uint64_t>(capacity)));
    const int available = static_cast<int>(count);

    // resize() only reallocates when growing past the vector's current
    // capacity; since MainComponent passes the same persistent vector every
    // tick and `available` stabilises quickly, this is a no-op after the
    // first couple of calls - no heap traffic in steady state.
    out.resize((size_t) available);

    for (int i = 0; i < available; ++i)
    {
        const size_t index = static_cast<size_t>((end - count + static_cast<uint64_t>(i)) % capacity);
        out[(size_t) i] = ring[index].load(std::memory_order_relaxed);
    }
}

void WaveformBuffer::clear()
{
    publishedWriteCount.store(0, std::memory_order_release);
    clearRequested.store(true, std::memory_order_release);
}

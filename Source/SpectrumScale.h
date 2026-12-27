#pragma once
#include <cmath>

// The analyzer distributes its points non-uniformly from 20 Hz to Nyquist.
// Both the plot grid and hover readout must use this same curve.
namespace SpectrumScale
{
    constexpr float minimumHz = 20.0f;
    constexpr float exponent = 0.72f;

    inline float frequency(float position, double rate)
    {
        const float nyquist = static_cast<float>(rate * 0.5);
        return minimumHz * std::pow(nyquist / minimumHz, std::pow(position, exponent));
    }

    inline float position(float hz, double rate)
    {
        const float nyquist = static_cast<float>(rate * 0.5);
        return std::pow(std::log(hz / minimumHz) / std::log(nyquist / minimumHz), 1.0f / exponent);
    }
}

// Adapted for Pulse from okku007/fxsound-macos (experimental, 5cb48a9), AGPL-3.0. See LICENSE and README.md.
#pragma once
#include <vector>

class EqCurveModel
{
public:
    struct Band
    {
        float frequencyHz;
        float gainDb;
    };

    static std::vector<float> computeCurveDb(const std::vector<Band>& bands,
                                             int numPoints,
                                             float minFreqHz,
                                             float maxFreqHz);

    static float inferQ(const std::vector<Band>& bands, int bandIndex);
};

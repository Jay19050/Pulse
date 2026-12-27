// Adapted for Pulse from okku007/fxsound-macos (experimental, 5cb48a9), AGPL-3.0. See LICENSE and README.md.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

inline std::vector<float> smoothDb(const std::vector<float>& db, int halfWidth)
{
    const int n = static_cast<int>(db.size());

    if (halfWidth <= 0 || n == 0)
        return db;

    std::vector<float> out(static_cast<size_t>(n));

    for (int i = 0; i < n; ++i)
    {
        const int lo = std::max(0, i - halfWidth);
        const int hi = std::min(n - 1, i + halfWidth);

        double power = 0.0;
        for (int j = lo; j <= hi; ++j)
            power += std::pow(10.0, static_cast<double>(db[static_cast<size_t>(j)]) / 10.0);

        power /= static_cast<double>(hi - lo + 1);
        out[static_cast<size_t>(i)] = static_cast<float>(10.0 * std::log10(power));
    }

    return out;
}

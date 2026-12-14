#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

// 1画素の時間範囲から最大音量を拾い、縮小表示でも短い発声を残す。
namespace Waveform
{
    inline float peak(const std::vector<float>& levels, float rate, float first, float last)
    {
        if (first >= last || levels.empty())
            return 0;
        const int begin = std::max(0, static_cast<int>(std::floor(first * rate)));
        const int end = std::min(static_cast<int>(levels.size()), static_cast<int>(std::ceil(last * rate)));
        if (begin >= end)
            return 0;
        return *std::max_element(levels.begin() + begin, levels.begin() + end);
    }
}

#pragma once
#include <algorithm>
#include <set>
#include <vector>

// 先頭は演出の開始。以降は表情ごとに開始、ピーク、終了の順で並べる。
struct TimelineKeys
{
    std::set<int> selected;
    std::vector<float> origin;
    int anchor = -1;

    void select(int index, bool toggle)
    {
        if (toggle && selected.erase(index))
            return;
        if (!toggle && !selected.count(index))
            selected.clear();
        selected.insert(index);
    }

    // 選択全体の移動量を制限し、未選択の隣接キーを追い越さないようにする。
    float constrain(float delta, float duration) const
    {
        for (int i : selected)
        {
            const bool first = i == 0 || (i - 1) % 3 == 0;
            const bool last = i % 3 == 0;
            const float low = first || selected.count(i - 1) ? 0 : origin[i - 1];
            const float high = last || selected.count(i + 1) ? duration : origin[i + 1];
            delta = std::max(low - origin[i], std::min(high - origin[i], delta));
        }
        return delta;
    }
};

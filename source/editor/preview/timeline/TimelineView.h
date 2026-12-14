#pragma once
#include <algorithm>

// 表示範囲は編集データから独立させ、ズームしても素材の時刻を変えない。
struct TimelineView
{
    float first = 0;
    float span = 0;
    bool fit = true;
    bool panning = false;
    bool ranging = false;
    bool rangeDragged = false;
    float anchor = 0;

    float timeAt(float fraction) const
    {
        return first + span * fraction;
    }
    float fractionAt(float time) const
    {
        return (time - first) / span;
    }

    void constrain(float duration)
    {
        if (fit || span >= duration || span <= 0)
        {
            first = 0;
            span = duration;
            fit = true;
        }
        else
            first = std::max(0.f, std::min(first, duration - span));
    }

    void zoom(float duration, float pivot, float factor)
    {
        const float time = timeAt(pivot);
        span = std::max(0.1f, span / factor);
        first = time - pivot * span;
        fit = false;
        constrain(duration);
    }

    void frame(float duration, float begin, float end)
    {
        span = std::max(0.1f, (end - begin) * 1.15f);
        first = (begin + end - span) * 0.5f;
        fit = false;
        constrain(duration);
    }
};

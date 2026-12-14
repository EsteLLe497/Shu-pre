#pragma once
#include <tuple>

// 時間と重みをともに 0～1 で扱う。制御点は時間順に並べる。
struct BlendCurve
{
    enum class Mode { Linear, Smooth, EaseIn, EaseOut, Bezier };
    Mode mode = Mode::Linear;
    float x1 = 0.33f, y1 = 0.0f;
    float x2 = 0.67f, y2 = 1.0f;

    bool operator==(const BlendCurve& other) const
    {
        return std::tie(mode, x1, y1, x2, y2) == std::tie(other.mode, other.x1, other.y1, other.x2, other.y2);
    }

    bool valid() const
    {
        return mode >= Mode::Linear && mode <= Mode::Bezier &&
               0 <= x1 && x1 <= x2 && x2 <= 1 && 0 <= y1 && y1 <= 1 && 0 <= y2 && y2 <= 1;
    }

    float sample(float time) const
    {
        if (time <= 0) return 0;
        if (time >= 1) return 1;
        switch (mode)
        {
        case Mode::Linear:  return time;
        case Mode::Smooth:  return time * time * (3 - 2 * time);
        case Mode::EaseIn:  return time * time;
        case Mode::EaseOut: return time * (2 - time);
        case Mode::Bezier:  return sampleBezier(time);
        }
        return time;
    }

private:
    static float cubic(float t, float a, float b)
    {
        const float u = 1 - t;
        return 3 * u * u * t * a + 3 * u * t * t * b + t * t * t;
    }

    float sampleBezier(float time) const
    {
        // 横軸が時間になるように x(t) = time を解いてから同じ t で重みを求める。
        float low = 0, high = 1;
        for (int i = 0; i < 18; ++i)
        {
            const float mid = (low + high) * 0.5f;
            if (cubic(mid, x1, x2) < time)
                low = mid;
            else
                high = mid;
        }
        return cubic((low + high) * 0.5f, y1, y2);
    }
};

#pragma once
#include "graphics/animation/BlendCurve.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <tuple>
#include <vector>

namespace Sequence
{
    constexpr float limit = 120.0f;
    constexpr float minimum = 0.01f;
    struct Clip
    {
        std::string name;
        bool voice = false;
        float start = 0, offset = 0, length = 0, source = 0;
        BlendCurve fadeIn;
        float end() const { return start + length; }
        float local(float t) const { return offset + std::max(0.f,std::min(length,t-start)); }
        bool operator==(const Clip& b) const
        {
            return std::tie(name,voice,start,offset,length,source,fadeIn) ==
                std::tie(b.name,b.voice,b.start,b.offset,b.length,b.source,b.fadeIn);
        }
    };
    using List = std::vector<Clip>;

    inline float end(const List& clips)
    {
        float result = 0;
        for (const auto& c : clips) result = std::max(result,c.end());
        return result;
    }

    // Each lane supports two simultaneous samples and an unambiguous fade direction.
    inline bool valid(const List& clips)
    {
        if (clips.size() > 256) return false;
        for (const auto& c : clips)
        {
            if (!c.fadeIn.valid() || c.name.empty() || c.name.size() > 512 || !std::isfinite(c.source) ||
                !(c.start >= 0 && c.offset >= 0 && c.length >= minimum-0.00001f &&
                  c.end() <= limit+0.0001f && c.offset+c.length <= c.source+0.0001f)) return false;
            int incoming = 0;
            for (const auto& other : clips)
            {
                if (other.voice != c.voice || &other == &c || other.start > c.start) continue;
                if (other.start == c.start || other.end() >= c.end()) return false;
                if (other.end() > c.start+0.00001f && ++incoming > 1) return false;
            }
        }
        return true;
    }

    struct Mix { int first = -1, second = -1; float weight = 0; };
    inline Mix sample(const List& clips, bool voice, float t)
    {
        Mix mix;
        int previous = -1, next = -1;
        for (int i = 0; i < static_cast<int>(clips.size()); ++i)
        {
            const auto& c = clips[i];
            if (c.voice != voice) continue;
            if (t < c.start)
            {
                if (next < 0 || c.start < clips[next].start) next = i;
            }
            else if (t >= c.end())
            {
                if (previous < 0 || c.end() > clips[previous].end()) previous = i;
            }
            else if (mix.first < 0) mix.first = i;
            else
            {
                mix.second = i;
                if (clips[mix.first].start > c.start) std::swap(mix.first,mix.second);
                const float start = clips[mix.second].start;
                mix.weight = clips[mix.second].fadeIn.sample((t-start)/(clips[mix.first].end()-start));
            }
        }
        if (!voice && mix.first < 0) mix.first = previous >= 0 ? previous : next;
        return mix;
    }

    inline float snap(const List& clips, int skip, float time, float step, float tolerance, float width = 0)
    {
        if (step <= 0) return time;
        float result = std::round(time/step)*step;
        for (int i = 0; i < static_cast<int>(clips.size()); ++i)
        {
            if (i == skip) continue;
            for (float edge : {clips[i].start,clips[i].end()})
                for (float target : {edge,edge-width})
                    if (std::abs(target-time) < tolerance)
                    {
                        result = target;
                        tolerance = std::abs(target-time);
                    }
        }
        return result;
    }

    inline Clip edit(Clip c, int edge, float time)
    {
        if (edge < 0)
        {
            const float start = std::max(std::max(0.f,c.start-c.offset),std::min(c.end()-minimum,time));
            c.offset = std::max(0.f,c.offset+start-c.start);
            c.length = c.end()-start;
            c.start = start;
        }
        else if (edge > 0)
            c.length = std::max(minimum,std::min(std::min(limit-c.start,c.source-c.offset),time-c.start));
        else c.start = std::max(0.f,std::min(limit-c.length,time));
        return c;
    }
}

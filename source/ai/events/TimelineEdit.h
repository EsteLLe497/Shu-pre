#pragma once
#include "ai/events/ConversationEvent.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace Dialogue
{
    // Time and lane together identify a key. Vector indices can change after a move.
    struct TimelineEdit
    {
        using Id = std::pair<int, Track>;
        using Selection = std::set<Id>;
        Selection selected;
        float zoom = 1;
        float left = 0; // Normalised offset into the full clip.
        int snap = 0;

        void pan(float offset)
        {
            left = std::max(0.0f, std::min(1.0f - 1.0f / zoom, left + offset));
        }
        void magnify(float factor, float anchor)
        {
            const float pivot = left + anchor / zoom;
            zoom = std::max(1.0f, std::min(256.0f, zoom * factor));
            pan(pivot - anchor / zoom - left);
        }
        bool contains(const Key& key) const { return selected.count({key.ms, key.track}) != 0; }

        int snapped(int ms, const Node& node, float pixelsPerMs, bool moving) const
        {
            if (!snap) return ms;
            if (snap == 6)
            {
                int result = ms;
                float best = 9;
                for (const auto& key : node.keys)
                {
                    if (moving && contains(key)) continue;
                    const float distance = std::abs(key.ms - ms) * pixelsPerMs;
                    if (distance < best) { result = key.ms; best = distance; }
                }
                return result;
            }
            const double rates[] = { 1, 100, 10, 24, 30, 60 };
            const double step = 1000.0 / rates[snap];
            return static_cast<int>(std::lround(std::round(ms / step) * step));
        }
        int constrain(int delta, int end) const
        {
            if (selected.empty()) return 0;
            return std::max(-selected.begin()->first, std::min(end - selected.rbegin()->first, delta));
        }
        bool canMove(const Node& node, int delta, int end) const
        {
            if (selected.empty() || constrain(delta, end) != delta) return false;
            size_t found = 0;
            for (const auto& k : node.keys)
            {
                if (contains(k)) ++found;
                else if (selected.count({ k.ms - delta, k.track })) return false;
            }
            return found == selected.size();
        }
        bool move(Node& node, int delta, int end)
        {
            if (!delta || !canMove(node, delta, end)) return false;
            Selection next;
            for (auto& key : node.keys)
                if (contains(key))
                {
                    key.ms += delta;
                    next.emplace(key.ms, key.track);
                }
            std::sort(node.keys.begin(), node.keys.end(), [](const Key& a, const Key& b) {
                return a.ms == b.ms ? a.track < b.track : a.ms < b.ms;
            });
            selected.swap(next);
            return true;
        }
        bool erase(Node& node)
        {
            const auto count = node.keys.size();
            node.keys.erase(std::remove_if(node.keys.begin(), node.keys.end(),
                [&](const Key& k){ return contains(k); }), node.keys.end());
            selected.clear();
            return count != node.keys.size();
        }
    };
}

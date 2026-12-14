#pragma once

#include "graphics/animation/BlendCurve.h"
#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace Dialogue
{
    enum class Layer { upper, gesture, gaze, face, mouth, count };
    enum class Mask { torsoAndArms, arms, leftArm, rightArm, torso };
    constexpr int layerCount = static_cast<int>(Layer::count);

    struct WeightKey
    {
        int ms;
        int percent;
    };

    struct LayerTrack
    {
        int percent = 100;
        int fadeIn = 0, fadeOut = 0;
        bool mute = false, solo = false;
        BlendCurve::Mode curve = BlendCurve::Mode::Smooth;
        std::vector<WeightKey> keys;

        bool valid() const
        {
            if (percent < 0 || percent > 100 || fadeIn < 0 || fadeIn > 180000 ||
                fadeOut < 0 || fadeOut > 180000 || curve < BlendCurve::Mode::Linear ||
                curve > BlendCurve::Mode::EaseOut || keys.size() > 8) return false;
            int last = -1;
            for (const auto& key : keys)
            {
                if (key.ms <= last || key.ms > 180000 || key.percent < 0 || key.percent > 100) return false;
                last = key.ms;
            }
            return true;
        }

        float keyPercent(int ms) const
        {
            if (keys.empty()) return 100;
            const auto next = std::lower_bound(keys.begin(), keys.end(), ms,
                [](const WeightKey& k, int time) { return k.ms < time; });
            if (next == keys.begin()) return float(keys.front().percent);
            if (next == keys.end()) return float(keys.back().percent);
            const auto& prev = *(next - 1);
            BlendCurve easing;
            easing.mode = curve;
            const float t = easing.sample(float(ms - prev.ms) / (next->ms - prev.ms));
            return prev.percent + (next->percent - prev.percent) * t;
        }

        float weight(int ms, int duration) const
        {
            BlendCurve easing;
            easing.mode = curve;
            float gain = percent * 0.01f;
            if (fadeIn) gain *= easing.sample(float(ms) / fadeIn);
            if (fadeOut && duration > 0) gain *= easing.sample(float(duration - ms) / fadeOut);
            return gain * (keyPercent(ms) * 0.01f);
        }

        bool insertKey(int ms, int value)
        {
            if (keys.size() >= 8 || ms < 0 || ms > 180000 || value < 0 || value > 100) return false;
            const auto pos = std::lower_bound(keys.begin(), keys.end(), ms,
                [](const WeightKey& k, int time) { return k.ms < time; });
            if (pos != keys.end() && pos->ms == ms) return false;
            keys.insert(pos, WeightKey{ms, value});
            return true;
        }

        bool moveKey(int index, int ms, int value)
        {
            if (index < 0 || index >= static_cast<int>(keys.size())) return false;
            const int low = index ? keys[index - 1].ms + 1 : 0;
            const int high = index + 1 < static_cast<int>(keys.size()) ? keys[index + 1].ms - 1 : 180000;
            ms = std::max(low, std::min(ms, high));
            value = std::max(0, std::min(value, 100));
            auto& key = keys[index];
            if (key.ms == ms && key.percent == value) return false;
            key = {ms, value};
            return true;
        }
    };

    struct LayerPose
    {
        std::string motion;
        Mask mask = Mask::torsoAndArms;
        bool additive = false;
        float seconds = 0;
        float upper = 0, gesture = 1, gaze = 1, face = 1, mouth = 1;
    };

    struct PerformanceLayers
    {
        std::array<LayerTrack, layerCount> tracks;
        std::string motion;
        Mask mask = Mask::torsoAndArms;
        bool additive = false;

        bool valid() const
        {
            if (mask < Mask::torsoAndArms || mask > Mask::torso || motion.size() > 64) return false;
            if (!motion.empty() && (motion.front() == ' ' || motion.back() == ' ' ||
                motion.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_- ") != std::string::npos))
                return false;
            return std::all_of(tracks.begin(), tracks.end(), [](const LayerTrack& t) { return t.valid(); });
        }

        bool customized() const
        {
            if (!motion.empty() || mask != Mask::torsoAndArms || additive) return true;
            for (const auto& t : tracks)
                if (t.percent != 100 || t.fadeIn || t.fadeOut || t.mute || t.solo ||
                    t.curve != BlendCurve::Mode::Smooth || !t.keys.empty()) return true;
            return false;
        }

        bool active(Layer layer) const
        {
            const auto& track = tracks[static_cast<int>(layer)];
            if (track.mute || (layer == Layer::upper && motion.empty())) return false;
            return track.solo || std::none_of(tracks.begin(), tracks.end(), [](const LayerTrack& t) { return t.solo; });
        }

        LayerPose sample(int ms, int duration) const
        {
            const auto weight = [&](Layer layer) {
                return active(layer) ? tracks[static_cast<int>(layer)].weight(ms, duration) : 0.0f;
            };
            return { motion, mask, additive, ms * 0.001f, weight(Layer::upper),
                weight(Layer::gesture), weight(Layer::gaze), weight(Layer::face), weight(Layer::mouth) };
        }
    };
}

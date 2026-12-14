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

        float weight(int ms, int duration) const
        {
            BlendCurve easing;
            easing.mode = curve;
            float gain = percent * 0.01f;
            if (fadeIn) gain *= easing.sample(float(ms) / fadeIn);
            if (fadeOut && duration > 0) gain *= easing.sample(float(duration - ms) / fadeOut);
            if (keys.empty()) return gain;
            const auto next = std::lower_bound(keys.begin(), keys.end(), ms,
                [](const WeightKey& k, int time) { return k.ms < time; });
            if (next == keys.begin()) return gain * keys.front().percent * 0.01f;
            if (next == keys.end()) return gain * keys.back().percent * 0.01f;
            const auto& prev = *(next - 1);
            const float t = easing.sample(float(ms - prev.ms) / (next->ms - prev.ms));
            return gain * (prev.percent + (next->percent - prev.percent) * t) * 0.01f;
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

        LayerPose sample(int ms, int duration) const
        {
            const bool solo = std::any_of(tracks.begin(), tracks.end(), [](const LayerTrack& t) { return t.solo; });
            const auto weight = [&](Layer layer) {
                const auto& t = tracks[static_cast<int>(layer)];
                return t.mute || (solo && !t.solo) ? 0.0f : t.weight(ms, duration);
            };
            return { motion, mask, additive, ms * 0.001f, motion.empty() ? 0.0f : weight(Layer::upper),
                weight(Layer::gesture), weight(Layer::gaze), weight(Layer::face), weight(Layer::mouth) };
        }
    };
}

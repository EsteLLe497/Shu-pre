#pragma once
#include "animation/rig/HumanoidRig.h"

namespace Rig
{
    // Keep the source and destination in the same frame of reference during in-place playback.
    inline void centerHorizontal(Skeleton& rig)
    {
        if (!rig.valid(hips)) return;
        const auto& root = rig.nodes[rig.mapping[hips]];
        const float dx = root.world.a4 - root.rest.a4;
        const float dz = root.world.c4 - root.rest.c4;
        for (auto& node : rig.nodes)
        {
            node.world.a4 -= dx;
            node.world.c4 -= dz;
        }
    }

    // Sample copies so inspecting a path never changes the live pose or playhead.
    struct MotionPath
    {
        static constexpr int intervals = 60;
        using Points = std::array<aiVector3D, intervals + 1>;
        Points source{}, target{};
        int part = -1;

        void update(const Skeleton& from, const Skeleton& to, const Settings& options, int selected)
        {
            if (part == selected && from.mapping == sourceMap && to.mapping == targetMap &&
                settings.inPlace == options.inPlace && settings.alignLimbs == options.alignLimbs &&
                settings.travel == options.travel) return;

            part = -1;
            if (from.duration <= 0 || !from.valid(selected) || !to.valid(selected)) return;
            Skeleton a = from, b = to;
            Pose pose;
            auto point = [selected](const Skeleton& skeleton) {
                const auto& m = skeleton.nodes[skeleton.mapping[selected]].world;
                return aiVector3D(m.a4,m.b4,m.c4);
            };
            for (int i = 0; i <= intervals; ++i)
            {
                a.sample(from.duration*i/intervals,false);
                if (!transfer(a,b,options,pose)) return;
                if (options.inPlace) centerHorizontal(a);
                source[i] = point(a);
                target[i] = point(b);
            }
            part = selected;
            sourceMap = from.mapping;
            targetMap = to.mapping;
            settings = options;
        }

    private:
        std::array<int,count> sourceMap{}, targetMap{};
        Settings settings;
    };
}

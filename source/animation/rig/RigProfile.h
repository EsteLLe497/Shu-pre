#pragma once
#include "animation/rig/HumanoidRig.h"

namespace Rig
{
    std::string profilePath(const Skeleton& source, const Skeleton& target);
    bool save(const std::string& path, const Skeleton& source, const Skeleton& target, const Settings& settings);
    bool load(const std::string& path, Skeleton& source, Skeleton& target, Settings& settings);
}

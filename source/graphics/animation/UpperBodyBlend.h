#pragma once
#include "ai/events/PerformanceLayers.h"
#include "assimp/scene.h"
#include <cstring>

namespace UpperBodyBlend
{
    // Explicit allow-list: root, legs, hair and procedural head bones stay untouched.
    inline bool includes(const char* name, Dialogue::Mask mask)
    {
        using Mask = Dialogue::Mask;
        if (std::strncmp(name, "mixamorig:", 10) == 0) name += 10;
        const bool torso = std::strcmp(name, "J_Bip_C_Spine") == 0 || std::strcmp(name, "J_Bip_C_Chest") == 0 ||
            std::strcmp(name, "J_Bip_C_UpperChest") == 0 || std::strcmp(name, "Spine") == 0 ||
            std::strcmp(name, "Spine1") == 0 || std::strcmp(name, "Spine2") == 0;
        if (torso) return mask == Mask::torso || mask == Mask::torsoAndArms;

        const bool left = std::strncmp(name, "J_Bip_L_", 8) == 0 || std::strncmp(name, "Left", 4) == 0;
        const bool right = std::strncmp(name, "J_Bip_R_", 8) == 0 || std::strncmp(name, "Right", 5) == 0;
        if ((!left && !right) || mask == Mask::torso || (left && mask == Mask::rightArm) ||
            (right && mask == Mask::leftArm)) return false;
        const char* part = name + (name[0] == 'J' ? 8 : left ? 4 : 5);
        for (const char* prefix : {"Shoulder", "UpperArm", "LowerArm", "Arm", "ForeArm", "Hand",
                                   "Thumb", "Index", "Middle", "Ring", "Little"})
            if (std::strncmp(part, prefix, std::strlen(prefix)) == 0) return true;
        return false;
    }

    inline aiQuaternion rotation(aiQuaternion base, aiQuaternion target, aiQuaternion first,
        const Dialogue::LayerPose& layer)
    {
        base.Normalize();
        target.Normalize();
        // Add the local difference from the first frame, not the source rest pose.
        if (layer.additive) target = base * first.Normalize().Conjugate() * target;
        aiQuaternion result;
        aiQuaternion::Interpolate(result, base, target.Normalize(), layer.upper);
        return result.Normalize();
    }
}

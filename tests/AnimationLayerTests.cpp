#include "ai/events/LayerMixer.h"
#include "graphics/animation/UpperBodyBlend.h"
#include "assimp/cimport.h"
#include "assimp/postprocess.h"
#include <cstdlib>
#include <cmath>
#include <cstdio>

namespace
{
    void check(bool passed)
    {
        if (!passed)
        {
            std::fprintf(stderr, "Animation layer check failed\n");
            std::exit(1);
        }
    }

    bool sameRotation(const aiQuaternion& a, const aiQuaternion& b)
    {
        const float dot = a.w*b.w + a.x*b.x + a.y*b.y + a.z*b.z;
        return std::abs(std::abs(dot) - 1) < 0.00001f;
    }
}

int main()
{
    using namespace Dialogue;
    using UpperBodyBlend::includes;
    check(!includes("J_Bip_C_Hips", Mask::torsoAndArms));
    check(!includes("J_Bip_C_Neck", Mask::torsoAndArms));
    check(!includes("J_Bip_R_UpperLeg", Mask::rightArm));
    check(includes("mixamorig:LeftForeArm", Mask::arms));
    check(includes("J_Bip_C_UpperChest", Mask::torso));
    check(!includes("J_Bip_L_Hand", Mask::rightArm));

    LayerPose layer;
    layer.face = 0.25f;
    layer.mouth = 0.5f;
    HeroineExpression::Weights result;
    const std::array<std::string, 5> vowels{"A", "I", "", "", ""};
    mixFace(result, layer, {{"A", 1.0f}, {"Brow", 1.0f}}, vowels, {0.5f, 0, 0.5f, 0, 0});
    check(result.size() == 2 && result[0].second == 0.75f && result[1].second == 0.25f);
    layer.mouth = layer.face = 0;
    mixFace(result, layer, {{"A", 1.0f}}, vowels, {1, 0, 0, 0, 0});
    check(result.empty());

    const auto flags = aiProcessPreset_TargetRealtime_MaxQuality | aiProcess_ConvertToLeftHanded;
    auto* seated = aiImportFile("asset/model/Player_Movement/heroine/Motions/Sitting.fbx", flags);
    auto* yawn = aiImportFile("asset/model/Player_Movement/Motions/IdleAkubi.fbx", flags);
    check(seated && seated->HasAnimations() && yawn && yawn->HasAnimations());
    int affected = 0, moving = 0;
    const auto& clip = *yawn->mAnimations[0];
    for (unsigned i = 0; i < clip.mNumChannels; ++i)
    {
        const auto& c = *clip.mChannels[i];
        if (!includes(c.mNodeName.C_Str(), Mask::leftArm) || !c.mNumRotationKeys) continue;
        check(!includes(c.mNodeName.C_Str(), Mask::rightArm));
        const auto* node = seated->mRootNode->FindNode(c.mNodeName);
        if (!node) continue;
        ++affected;
        aiVector3D scale, position;
        aiQuaternion base;
        node->mTransformation.Decompose(scale, base, position);
        base.Normalize();
        auto first = c.mRotationKeys[0].mValue;
        first.Normalize();
        layer.upper = 1;
        layer.additive = true;
        check(sameRotation(UpperBodyBlend::rotation(base, first, first, layer), base));
        for (unsigned j = 1; j < c.mNumRotationKeys; ++j)
        {
            auto target = c.mRotationKeys[j].mValue;
            target.Normalize();
            const float dot = target.w*first.w + target.x*first.x + target.y*first.y + target.z*first.z;
            if (std::abs(dot) > 0.9999f) continue;
            check(!sameRotation(UpperBodyBlend::rotation(base, target, first, layer), base));
            layer.additive = false;
            check(sameRotation(UpperBodyBlend::rotation(base, target, first, layer), target));
            layer.upper = 0;
            check(sameRotation(UpperBodyBlend::rotation(base, target, first, layer), base));
            ++moving;
            break;
        }
    }
    aiReleaseImport(seated);
    aiReleaseImport(yawn);
    std::printf("Sitting / IdleAkubi: %d matching left arm channels, %d animated\n", affected, moving);
    return affected && moving ? 0 : 1;
}

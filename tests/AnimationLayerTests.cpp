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

    void testLayerEditing()
    {
        using namespace Dialogue;
        PerformanceLayers layers;
        auto& track = layers.tracks[static_cast<int>(Layer::face)];
        track.percent = 60;
        track.fadeIn = 1000;
        track.curve = BlendCurve::Mode::Linear;
        check(track.insertKey(1000, 80));
        check(track.insertKey(0, 20));
        check(!track.insertKey(1000, 50));
        check(!track.insertKey(180001, 30));
        const float before = layers.sample(500, 2000).face;
        check(std::abs(before - 0.15f) < 0.00001f);
        check(track.insertKey(500, static_cast<int>(std::lround(track.keyPercent(500)))));
        check(track.keys[1].percent == 50);
        check(std::abs(layers.sample(500, 2000).face - before) < 0.00001f);
        check(track.moveKey(1, -5, 120));
        check(track.keys[1].ms == 1 && track.keys[1].percent == 100);
        check(track.moveKey(1, 2500, -10));
        check(track.keys[1].ms == 999 && track.keys[1].percent == 0);
        check(!track.moveKey(1, 999, 0) && !track.moveKey(3, 200, 25));
        for (int i = 1; i <= 5; ++i) check(track.insertKey(1000 + i, 75));
        check(!track.insertKey(2000, 80) && track.valid());
        track.mute = true;
        check(!layers.active(Layer::face) && layers.sample(500, 2000).face == 0);
        check(track.keyPercent(500) > 0);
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
    testLayerEditing();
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

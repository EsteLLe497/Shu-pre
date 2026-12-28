#include "animation/rig/RigProfile.h"
#include "animation/rig/MotionPath.h"
#include <fstream>
#include <filesystem>
#include <assimp/cimport.h>
#include <assimp/postprocess.h>
#include <cassert>
#include <cstdio>
#include <memory>

namespace
{
    auto load(const char* file)
    {
        const auto* scene = aiImportFile(file, aiProcessPreset_TargetRealtime_MaxQuality | aiProcess_ConvertToLeftHanded);
        assert(scene);
        return std::unique_ptr<const aiScene, decltype(&aiReleaseImport)>(scene, aiReleaseImport);
    }

    aiVector3D pos(const aiMatrix4x4& m) { return {m.a4,m.b4,m.c4}; }
}

int main()
{
    using namespace Rig;
    const auto walk = load("asset/model/Player_Movement/Motions/FemaleWalk.fbx");
    const auto heroine = load("asset/model/Player_Movement/heroine.fbx");
    Skeleton src, dst;
    src.read(*walk, walk->mAnimations[0]);
    dst.read(*heroine);
    printf("walk %d, heroine %d, leg lengths %.2f %.2f\n",src.matched(),dst.matched(),src.legLength(),dst.legLength());
    assert(src.matched() >= 18 && dst.matched() >= 18);
    Pose pose;
    Settings options;
    options.alignLimbs = false;
    assert(transfer(src,dst,options,pose));
    for (const auto& node : dst.nodes) assert((pos(node.world)-pos(node.rest)).Length() < .01f);

    // Simulate a Mixamo naming scheme, including a different arm bind direction.
    for (int i = 0; i < count; ++i)
        if (src.mapping[i] >= 0) src.nodes[src.mapping[i]].name = std::string("mixamorig:") + slots[i].mixamo;
    const auto original = src.mapping;
    src.detect();
    assert(src.mapping == original);
    options.alignLimbs = true;
    auto& elbow = dst.nodes[dst.mapping[leftElbow]];
    elbow.local.b4 -= 5;
    elbow.rest = dst.nodes[elbow.parent].rest * elbow.local;
    for (int frame = 0; frame <= 60; ++frame)
    {
        src.sample(src.duration * frame / 60, false);
        options.alignLimbs = false;
        assert(transfer(src,dst,options,pose));
        const auto before = measureLimbs(src,dst);
        options.alignLimbs = true;
        assert(transfer(src,dst,options,pose));
        const auto after = measureLimbs(src,dst);
        assert(before.segments == 8 && after.segments == 8 && after.degrees < before.degrees);
        if (!frame) printf("Changed elbow test: %.4f -> %.4f degrees\n",before.degrees,after.degrees);
        auto direction = [](const Skeleton& rig) {
            return (pos(rig.nodes[rig.mapping[leftElbow]].world) -
                    pos(rig.nodes[rig.mapping[leftArm]].world)).Normalize();
        };
        assert((direction(src)-direction(dst)).Length() < .002f);
        for (const auto& item : pose)
        {
            const auto& node = dst.nodes[dst.find(item.first)];
            if (item.first != dst.nodes[dst.mapping[hips]].name)
                assert((pos(item.second)-pos(node.local)).Length() < .001f);
            assert(std::isfinite(item.second.Determinant()));
        }
    }
    src.sample(0,true);
    src.nodes[src.mapping[hips]].world.a4 += 10;
    auto& root = dst.nodes[dst.mapping[hips]];
    assert(transfer(src,dst,options,pose));
    assert(std::abs(root.world.a4-root.rest.a4-10*dst.legLength()/src.legLength()) < .001f);
    options.inPlace = true;
    assert(transfer(src,dst,options,pose));
    assert(std::abs(root.world.a4-root.rest.a4) < .001f);
    const std::string path = ".codex-build/rig-test.json";
    dst.assign(leftToes,-1);
    assert(save(path,src,dst,options));
    dst.detect();
    options.inPlace = false;
    assert(load(path,src,dst,options));
    assert(options.inPlace && dst.mapping[leftToes] < 0);
    assert(!load(path,dst,src,options));
    const auto previous = dst.mapping;
    std::ofstream(path) << "{";
    assert(!load(path,src,dst,options) && dst.mapping == previous);
    // A change of source bone axes must cancel when computing its rest-relative delta.
    src.sample(.25,false);
    options.alignLimbs = false;
    assert(transfer(src,dst,options,pose));
    const auto wrist = dst.nodes[dst.mapping[leftHand]].world;
    aiMatrix4x4 axis;
    aiMatrix4x4::RotationY(.75f,axis);
    auto& arm = src.nodes[src.mapping[leftArm]];
    arm.rest *= axis;
    arm.world *= axis;
    assert(transfer(src,dst,options,pose));
    assert((pos(wrist)-pos(dst.nodes[dst.mapping[leftHand]].world)).Length() < .001f);

    dst.read(*heroine);
    options = {};
    for (const auto& entry : std::filesystem::recursive_directory_iterator("asset/model/Player_Movement"))
    {
        if (entry.path().parent_path().filename() != "Motions" || entry.path().extension() != ".fbx") continue;
        const auto file = load(entry.path().string().c_str());
        assert(file->HasAnimations());
        Skeleton clip;
        clip.read(*file,file->mAnimations[0]);
        assert(clip.valid(hips) && clip.duration > 0);
        for (int frame = 0; frame <= 60; ++frame)
        {
            clip.sample(clip.duration * frame / 60,false);
            assert(transfer(clip,dst,options,pose));
            const auto error = measureLimbs(clip,dst);
            assert(error.segments > 0 && std::isfinite(error.degrees));
            for (const auto& item : pose) assert(std::isfinite(item.second.Determinant()));
        }
        printf("%s %d/%d\n",entry.path().filename().string().c_str(),clip.matched(),count);
    }
    const auto beforePath = dst.nodes[dst.mapping[leftHand]].world;
    MotionPath pathSamples;
    pathSamples.update(src,dst,options,leftHand);
    assert(pathSamples.part == leftHand && dst.nodes[dst.mapping[leftHand]].world == beforePath);
    src.sample(src.duration * .5,false);
    assert(transfer(src,dst,options,pose));
    assert((pathSamples.target[30]-pos(dst.nodes[dst.mapping[leftHand]].world)).Length() < .001f);
    options.inPlace = true;
    pathSamples.update(src,dst,options,hips);
    const auto origin = pos(src.nodes[src.mapping[hips]].rest);
    for (const auto& point : pathSamples.source)
        assert(std::abs(point.x-origin.x) < .001f && std::abs(point.z-origin.z) < .001f);
    dst.assign(hips,-1);
    pathSamples.update(src,dst,options,leftHand);
    assert(pathSamples.part == -1);
    assert(!transfer(src,dst,options,pose) && pose.empty());
}

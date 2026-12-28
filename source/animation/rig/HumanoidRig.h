#pragma once
#include <assimp/scene.h>
#include <array>
#include <string>
#include <vector>

namespace Rig
{
    enum Part
    {
        hips, spine, chest, upperChest, neck, head,
        leftShoulder, leftArm, leftElbow, leftHand,
        rightShoulder, rightArm, rightElbow, rightHand,
        leftThigh, leftKnee, leftFoot, leftToes,
        rightThigh, rightKnee, rightFoot, rightToes, count
    };

    struct Slot
    {
        const char* id;
        const char* vroid;
        const char* mixamo;
        const char* label;
        int parent;
    };
    extern const Slot slots[count];

    struct Node
    {
        std::string name;
        int parent;
        aiMatrix4x4 local, rest, world;
        const aiNodeAnim* channel = nullptr;
    };

    // The imported scene owns the animation keys and must outlive this view.
    struct Skeleton
    {
        std::vector<Node> nodes;
        std::array<int, count> mapping;
        double rate = 1, duration = 0;
        void read(const aiScene& scene, const aiAnimation* animation = nullptr);
        void detect();
        int find(const std::string& name) const;
        int part(int index) const;
        int matched() const;
        bool valid(int slot) const;
        void assign(int slot, int index);
        float legLength() const;
        void sample(double seconds, bool rest);
        Skeleton() { mapping.fill(-1); }
    };

    struct Settings
    {
        bool alignLimbs = true;
        bool inPlace = false;
        float travel = 1;
    };

    struct LimbError { float degrees = 0; int segments = 0; };
    LimbError measureLimbs(const Skeleton& source, const Skeleton& target);

    using Pose = std::vector<std::pair<std::string, aiMatrix4x4>>;
    bool transfer(const Skeleton& source, Skeleton& target, const Settings& settings, Pose& pose);
}

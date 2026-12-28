#include "animation/rig/HumanoidRig.h"
#include <algorithm>
#include <cmath>
#include <type_traits>
#include <unordered_map>

namespace Rig
{
    const Slot slots[count] = {
        {"Hips", "J_Bip_C_Hips", "Hips", u8"腰", -1},
        {"Spine", "J_Bip_C_Spine", "Spine", u8"背骨", 0},
        {"Chest", "J_Bip_C_Chest", "Spine1", u8"胸", 1},
        {"UpperChest", "J_Bip_C_UpperChest", "Spine2", u8"上胸", 2},
        {"Neck", "J_Bip_C_Neck", "Neck", u8"首", 3},
        {"Head", "J_Bip_C_Head", "Head", u8"頭", 4},
        {"LeftShoulder", "J_Bip_L_Shoulder", "LeftShoulder", u8"左肩", 3},
        {"LeftUpperArm", "J_Bip_L_UpperArm", "LeftArm", u8"左上腕", 6},
        {"LeftLowerArm", "J_Bip_L_LowerArm", "LeftForeArm", u8"左前腕", 7},
        {"LeftHand", "J_Bip_L_Hand", "LeftHand", u8"左手", 8},
        {"RightShoulder", "J_Bip_R_Shoulder", "RightShoulder", u8"右肩", 3},
        {"RightUpperArm", "J_Bip_R_UpperArm", "RightArm", u8"右上腕", 10},
        {"RightLowerArm", "J_Bip_R_LowerArm", "RightForeArm", u8"右前腕", 11},
        {"RightHand", "J_Bip_R_Hand", "RightHand", u8"右手", 12},
        {"LeftUpperLeg", "J_Bip_L_UpperLeg", "LeftUpLeg", u8"左太もも", 0},
        {"LeftLowerLeg", "J_Bip_L_LowerLeg", "LeftLeg", u8"左すね", 14},
        {"LeftFoot", "J_Bip_L_Foot", "LeftFoot", u8"左足", 15},
        {"LeftToeBase", "J_Bip_L_ToeBase", "LeftToeBase", u8"左つま先", 16},
        {"RightUpperLeg", "J_Bip_R_UpperLeg", "RightUpLeg", u8"右太もも", 0},
        {"RightLowerLeg", "J_Bip_R_LowerLeg", "RightLeg", u8"右すね", 18},
        {"RightFoot", "J_Bip_R_Foot", "RightFoot", u8"右足", 19},
        {"RightToeBase", "J_Bip_R_ToeBase", "RightToeBase", u8"右つま先", 20},
    };

    void Skeleton::read(const aiScene& scene, const aiAnimation* animation)
    {
        nodes.clear();
        std::unordered_map<std::string, const aiNodeAnim*> channels;
        rate = animation && animation->mTicksPerSecond > 0 ? animation->mTicksPerSecond : 60;
        duration = animation ? animation->mDuration / rate : 0;
        if (animation)
            for (unsigned i = 0; i < animation->mNumChannels; ++i)
                channels.emplace(animation->mChannels[i]->mNodeName.C_Str(), animation->mChannels[i]);

        const auto visit = [&](auto&& self, const aiNode& node, int parent) -> void {
            const int index = static_cast<int>(nodes.size());
            const auto rest = parent < 0 ? node.mTransformation : nodes[parent].rest * node.mTransformation;
            const auto channel = channels.find(node.mName.C_Str());
            nodes.push_back({node.mName.C_Str(), parent, node.mTransformation, rest, rest,
                channel == channels.end() ? nullptr : channel->second});
            for (unsigned i = 0; i < node.mNumChildren; ++i) self(self, *node.mChildren[i], index);
        };
        if (scene.mRootNode) visit(visit, *scene.mRootNode, -1);
        detect();
    }

    int Skeleton::find(const std::string& name) const
    {
        for (int i = 0; i < static_cast<int>(nodes.size()); ++i)
            if (nodes[i].name == name) return i;
        return -1;
    }

    int Skeleton::part(int index) const
    {
        if (index < 0) return -1;
        for (int i = 0; i < count; ++i)
            if (mapping[i] == index) return i;
        return -1;
    }

    void Skeleton::assign(int slot, int index)
    {
        if (slot < 0 || slot >= count || index < -1 || index >= static_cast<int>(nodes.size())) return;
        const int old = part(index);
        if (old >= 0) mapping[old] = -1;
        mapping[slot] = index;
    }

    void Skeleton::detect()
    {
        mapping.fill(-1);
        for (int i = 0; i < count; ++i)
        {
            const auto& s = slots[i];
            int index = find(s.vroid);
            if (index < 0) index = find(std::string("mixamorig:") + s.mixamo);
            if (index < 0) index = find(std::string("mixamorig") + s.mixamo);
            if (index < 0) index = find(s.mixamo);
            if (index < 0)
                index = find(s.id);
            if (index >= 0 && part(index) < 0) mapping[i] = index;
        }
    }

    bool Skeleton::valid(int slot) const
    {
        if (mapping[slot] < 0) return false;
        int parent = slots[slot].parent;
        while (parent >= 0 && mapping[parent] < 0) parent = slots[parent].parent;
        if (parent < 0) return true;
        for (int i = nodes[mapping[slot]].parent; i >= 0; i = nodes[i].parent)
            if (i == mapping[parent]) return true;
        return false;
    }

    int Skeleton::matched() const
    {
        int n = 0;
        for (int i = 0; i < count; ++i) if (valid(i)) ++n;
        return n;
    }

    namespace
    {
        aiVector3D position(const aiMatrix4x4& m) { return {m.a4, m.b4, m.c4}; }

        aiQuaternion rotation(const aiMatrix4x4& m)
        {
            aiVector3D scale, translation;
            aiQuaternion q;
            m.Decompose(scale, q, translation);
            return q.Normalize();
        }

        template<class Key, class Value>
        Value interpolate(const Key* keys, unsigned size, double time, Value fallback)
        {
            if (!size) return fallback;
            if (time <= keys[0].mTime) return keys[0].mValue;
            if (time >= keys[size-1].mTime) return keys[size-1].mValue;
            const auto* next = std::upper_bound(keys, keys + size, time,
                [](double t, const Key& key) { return t < key.mTime; });
            const auto& first = next[-1];
            const float t = static_cast<float>((time - first.mTime) / (next->mTime - first.mTime));
            if constexpr (std::is_same_v<Value, aiQuaternion>)
            {
                aiQuaternion q;
                aiQuaternion::Interpolate(q, first.mValue, next->mValue, t);
                return q.Normalize();
            }
            else return first.mValue * (1-t) + next->mValue * t;
        }
    }

    void Skeleton::sample(double seconds, bool rest)
    {
        const double tick = std::clamp(seconds, 0.0, duration) * rate;
        for (auto& node : nodes)
        {
            auto local = node.local;
            if (!rest && node.channel)
            {
                const auto& c = *node.channel;
                aiVector3D s, p;
                aiQuaternion q;
                local.Decompose(s, q, p);
                local = aiMatrix4x4(interpolate(c.mScalingKeys, c.mNumScalingKeys, tick, s),
                    interpolate(c.mRotationKeys, c.mNumRotationKeys, tick, q),
                    interpolate(c.mPositionKeys, c.mNumPositionKeys, tick, p));
            }
            node.world = node.parent < 0 ? local : nodes[node.parent].world * local;
        }
    }

    float Skeleton::legLength() const
    {
        for (int first : {leftThigh, rightThigh})
        {
            if (!valid(first) || !valid(first+1) || !valid(first+2)) continue;
            auto point = [&](int part) { return position(nodes[mapping[part]].rest); };
            return (point(first)-point(first+1)).Length() + (point(first+1)-point(first+2)).Length();
        }
        return 0;
    }

    namespace
    {
        aiQuaternion facing(const Skeleton& rig)
        {
            if (!rig.valid(leftThigh) || !rig.valid(rightThigh)) return {};
            auto hip = [&](int part) { return position(rig.nodes[rig.mapping[part]].rest); };
            const auto axis = hip(leftThigh) - hip(rightThigh);
            return aiQuaternion(aiVector3D(0,1,0), -std::atan2(axis.z, axis.x));
        }

        // Match the animated direction of the limb, keeping its transferred twist.
        aiQuaternion align(aiVector3D from, aiVector3D to)
        {
            if (from.SquareLength() < 1e-10f || to.SquareLength() < 1e-10f) return {};
            from.Normalize();
            to.Normalize();
            const float dot = std::clamp(from * to, -1.f, 1.f);
            auto axis = from ^ to;
            if (axis.SquareLength() < 1e-10f)
            {
                if (dot > 0) return {};
                axis = from ^ (std::abs(from.x) < .9f ? aiVector3D(1,0,0) : aiVector3D(0,1,0));
            }
            return aiQuaternion(axis.Normalize(), std::acos(dot));
        }

        bool limb(int part)
        {
            return part == leftArm || part == leftElbow || part == rightArm || part == rightElbow ||
                part == leftThigh || part == leftKnee || part == rightThigh || part == rightKnee;
        }
    }

    LimbError measureLimbs(const Skeleton& source, const Skeleton& target)
    {
        LimbError result;
        if (!source.valid(hips) || !target.valid(hips)) return result;
        const auto basis = facing(target) * facing(source).Conjugate();
        for (int i = 0; i < count; ++i)
        {
            if (!limb(i) || !source.valid(i) || !source.valid(i+1) ||
                !target.valid(i) || !target.valid(i+1)) continue;
            const auto segment = [i](const Skeleton& rig) {
                return position(rig.nodes[rig.mapping[i+1]].world) - position(rig.nodes[rig.mapping[i]].world);
            };
            const auto a = basis.Rotate(segment(source));
            const auto b = segment(target);
            if (a.SquareLength() < 1e-10f || b.SquareLength() < 1e-10f) continue;
            result.degrees += std::atan2((a ^ b).Length(),a * b) * 57.2957795f;
            ++result.segments;
        }
        if (result.segments) result.degrees /= result.segments;
        return result;
    }

    bool transfer(const Skeleton& source, Skeleton& target, const Settings& settings, Pose& pose)
    {
        pose.clear();
        if (!source.valid(hips) || !target.valid(hips)) return false;
        const float length = source.legLength();
        const float ratio = length > 0 && target.legLength() > 0 ? target.legLength() / length : 1;
        const auto basis = facing(target) * facing(source).Conjugate();
        const auto inverseBasis = aiQuaternion(basis).Conjugate();
        for (int i = 0; i < static_cast<int>(target.nodes.size()); ++i)
        {
            auto& node = target.nodes[i];
            const auto parent = node.parent < 0 ? aiMatrix4x4{} : target.nodes[node.parent].world;
            const int part = target.part(i);
            if (part < 0 || !target.valid(part) || !source.valid(part))
            {
                node.world = parent * node.local;
                continue;
            }

            // Transfer a world-space rotation delta, never the source's local axes or bone lengths.
            const auto& src = source.nodes[source.mapping[part]];
            const auto delta = basis * rotation(src.world) * rotation(src.rest).Conjugate() * inverseBasis;
            auto orientation = delta * rotation(node.rest);
            if (settings.alignLimbs && limb(part) && source.valid(part+1) && target.valid(part+1))
            {
                const auto& end = target.nodes[target.mapping[part+1]];
                const auto& goal = source.nodes[source.mapping[part+1]];
                const auto from = delta.Rotate(position(end.rest) - position(node.rest));
                const auto to = basis.Rotate(position(goal.world) - position(src.world));
                orientation = align(from, to) * orientation;
            }
            aiVector3D scale, offset;
            aiQuaternion rest;
            node.local.Decompose(scale, rest, offset);
            if (part == hips)
            {
                auto travel = basis.Rotate(position(src.world) - position(src.rest)) * ratio;
                const float amount = settings.inPlace ? 0 : settings.travel;
                travel.x *= amount;
                travel.z *= amount;
                if (std::abs(parent.Determinant()) < 1e-12f) { pose.clear(); return false; }
                offset = aiMatrix4x4(parent).Inverse() * (position(node.rest) + travel);
            }
            auto localRotation = rotation(parent).Conjugate() * orientation;
            const aiMatrix4x4 local(scale, localRotation.Normalize(), offset);
            node.world = parent * local;
            pose.emplace_back(node.name, local);
        }
        return true;
    }
}

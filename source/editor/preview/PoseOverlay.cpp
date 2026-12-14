#include "editor/preview/PoseOverlay.h"
#include "imgui/imgui.h"
#include <algorithm>
#include <cmath>
#include <string_view>

namespace
{
    bool mainJoint(std::string_view name)
    {
        constexpr const char* terms[] = {"Hip", "Spine", "Chest", "Neck", "Head", "Shoulder",
            "Arm", "Hand", "Leg", "Foot", "Toe", "Pelvis", "Thigh", "Calf", "Elbow", "Wrist", "Knee"};
        if (name.find("Armature") != name.npos) return false;
        const auto hand = name.find("Hand");
        if (hand != name.npos && name.substr(hand) != "Hand") return false;
        for (const auto* term : terms)
            if (name.find(term) != name.npos) return true;
        return false;
    }
}

void PoseOverlay::reset()
{
    before.clear();
    after.clear();
    selected = -1;
}

void PoseOverlay::controls()
{
    ImGui::SeparatorText(u8"ポーズ比較");
    ImGui::Checkbox(u8"ボーン", &bones);
    ImGui::SetItemTooltip(u8"左クリックで関節を選択。空白で解除");
    ImGui::SameLine();
    ImGui::Checkbox(u8"ゴースト", &ghost);
    ImGui::SetItemTooltip(u8"同じ時刻の補正前をオレンジで重ねます。表示中のみ追加描画します");
    if (bones)
    {
        if (ImGui::Checkbox(u8"細部も表示", &detailed)) selected = -1;
        ImGui::SetItemTooltip(u8"指や髪を含む全ノードを表示");
        if (selected >= 0 && selected < static_cast<int>(after.size()))
            ImGui::TextWrapped("%s", after[selected].name.c_str());
        else ImGui::TextDisabled(u8"関節をクリックして選択");
    }
    if (ghost)
    {
        ImGui::SetNextItemWidth(-80);
        ImGui::SliderFloat(u8"濃さ", &opacity, 0.05f, 0.9f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        if (!meshAvailable) ImGui::TextWrapped(u8"メッシュ比較は利用できません。骨格のみ表示します。");
        else if (before.empty()) ImGui::TextDisabled(u8"ベースのモーションを選択してください");
    }
}

bool PoseOverlay::draw(DirectX::FXMMATRIX transform, DirectX::XMFLOAT4 viewport,
    bool interactive, const std::vector<bool>& highlighted)
{
    using namespace DirectX;
    if ((!bones && !ghost) || after.empty() || viewport.z <= 0 || viewport.w <= 0) return false;
    const bool compare = ghost && before.size() == after.size();
    const bool all = detailed && bones;
    const auto project = [&](const std::vector<JointPose>& joints, std::vector<Point>& out) {
        out.resize(joints.size());
        for (size_t i = 0; i < joints.size(); ++i)
        {
            const auto& j = joints[i];
            const auto clip = XMVector4Transform(XMVectorSet(j.x,j.y,j.z,1), transform);
            const float w = XMVectorGetW(clip);
            const float z = XMVectorGetZ(clip);
            if (!(w > 0.0001f && z >= 0 && z <= w)) { out[i] = {}; continue; }
            const float x = viewport.x + (0.5f + 0.5f * XMVectorGetX(clip) / w) * viewport.z;
            const float y = viewport.y + (0.5f - 0.5f * XMVectorGetY(clip) / w) * viewport.w;
            out[i] = {x,y,z/w,std::isfinite(x) && std::isfinite(y)};
        }
    };
    project(after, points);
    if (compare) project(before, reference);

    // Unknown rigs fall back to weighted joints. Skip hidden ancestors in the compact view.
    const bool humanoid = !weightedOnly && std::any_of(after.begin(), after.end(),
        [](const JointPose& j) { return j.weighted && mainJoint(j.name); });
    parents.resize(after.size());
    const ImVec2 lo{viewport.x,viewport.y}, hi{lo.x+viewport.z,lo.y+viewport.w};
    const auto mouse = ImGui::GetMousePos();
    const bool picking = interactive && bones && !ImGui::GetIO().KeyAlt &&
        mouse.x >= lo.x && mouse.y >= lo.y && mouse.x < hi.x && mouse.y < hi.y;
    int hit = -1;
    float best = 100;
    for (int i = 0; i < static_cast<int>(after.size()); ++i)
    {
        const auto& j = after[i];
        int parent = j.parent;
        while (parent >= 0 && parent < i && parents[parent] == -2) parent = after[parent].parent;
        const bool show = all || (humanoid ? mainJoint(j.name) : j.weighted);
        parents[i] = show ? (parent < i ? parent : -1) : -2;
        const auto& p = points[i];
        if (!picking || !show || !p.visible || p.x < lo.x || p.x > hi.x || p.y < lo.y || p.y > hi.y) continue;
        const float dx = p.x - mouse.x, dy = p.y - mouse.y;
        const float distance = dx*dx + dy*dy;
        if (distance < best || (distance == best && hit >= 0 && p.z < points[hit].z))
        {
            best = distance;
            hit = i;
        }
    }
    const bool clicked = picking && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    if (clicked) selected = hit;
    if (hit >= 0)
    {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetTooltip("%s", after[hit].name.c_str());
    }

    auto* draw = ImGui::GetBackgroundDrawList();
    draw->PushClipRect(lo, hi);
    const auto orange = IM_COL32(255,157,66,static_cast<int>(opacity * 255));
    constexpr auto outline = IM_COL32(14,23,35,210);
    constexpr auto mint = IM_COL32(86,235,193,255);
    constexpr auto normal = IM_COL32(189,212,240,215);
    const auto lines = [&](const std::vector<Point>& pose, bool base) {
        for (int i = 0; i < static_cast<int>(pose.size()); ++i)
        {
            const auto& b = pose[i];
            const int parent = parents[i];
            if (parent < 0 || !b.visible || !pose[parent].visible) continue;
            const auto& a = pose[parent];
            const bool emphasis = i < static_cast<int>(highlighted.size()) && highlighted[i];
            if (!base) draw->AddLine({a.x,a.y},{b.x,b.y},outline,4);
            draw->AddLine({a.x,a.y},{b.x,b.y},base ? orange : emphasis ? mint : normal,base ? 4.f : 2.f);
        }
    };
    if (compare && (bones || !meshAvailable)) lines(reference, true);
    if (bones || (compare && !meshAvailable)) lines(points, false);
    if (bones)
    {
        for (int i = 0; i < static_cast<int>(points.size()); ++i)
        {
            const auto& p = points[i];
            if (!p.visible || parents[i] == -2) continue;
            const bool focus = selected == i || hit == i;
            const float radius = focus ? 6.f : all ? 2.5f : 4.f;
            draw->AddCircleFilled({p.x,p.y}, radius + 1.5f, outline);
            const bool marked = i < static_cast<int>(highlighted.size()) && highlighted[i];
            draw->AddCircleFilled({p.x,p.y}, radius, focus ? IM_COL32(255,211,103,255) : marked ? mint : normal);
        }
    }
    draw->PopClipRect();
    return clicked && hit >= 0;
}

#include "framework/main.h"
#include "editor/preview/PartEditor.h"
#include "graphics/animation/animationModel.h"
#include "imgui/imgui.h"

// スカートのプレビュー操作。物理計算は SkirtCloth.cpp にまとめる。
void PartEditor::prepareCloth(AnimationModel& model, float seated)
{
    cloth.settings = data.cloth;
    const bool wasSitting = cloth.sitting;
    cloth.sitting = false;
    aiVector3D hips, knees;
    model.fitSkirtLegs(cloth,hips,knees);

    // 両脚の付け根の中点を座面の基準にする。膝のある側が前。
    if (seated > .5f && cloth.legs.size() == 4)
    {
        cloth.seat = hips;
        cloth.seat.y += data.cloth.seatHeight;
        cloth.forward = knees-hips;
        cloth.forward.y = 0;
        cloth.sitting = cloth.forward.Length() > .01f;
        if (cloth.sitting) cloth.forward.Normalize();
    }
    if (wasSitting != cloth.sitting) cloth.reset();

    for (auto& point : cloth.points)
    {
        const unsigned index = offsets[cloth.mesh]+point.vertex;
        point.weight = bypassWeights ? 1.f : data.influence[index]*.01f;
        if (group(cloth.mesh,point.vertex) != Clothes) point.weight = 0;
    }
    model.useCloth(cloth,clothTime);
}

// 既に塗った部分があれば、自動生成では上書きしない。
void PartEditor::initializeWeights()
{
    const unsigned offset = offsets[cloth.mesh];
    for (const auto& point : cloth.points)
        if (data.influence[offset+point.vertex] != 100) return;
    cloth.autoWeight(data.influence,offset);
}

void PartEditor::trySitting()
{
    if (!hasSkirt()) return;
    if (!data.cloth.enabled)
    {
        history.record(data,false);
        data.cloth.enabled = true;
        initializeWeights();
    }
    region = Clothes;
    tool = Pick;
    weightMode = highlight = bypassWeights = paused = false;
    showColliders = true;
    cloth.reset();
    message.clear();
}

bool PartEditor::drawClothSettings()
{
    if (cloth.mesh < 0)
    {
        ImGui::TextDisabled(u8"スカートの頂点なし");
        return false;
    }

    auto& c = data.cloth;
    bool changed = ImGui::Checkbox(u8"スカート物理 (XPBD)",&c.enabled);
    if (changed)
    {
        cloth.reset();
        if (c.enabled) initializeWeights();
    }
    if (!c.enabled) return changed;

    ImGui::TextDisabled(u8"%d 頂点  /  %d 辺",int(cloth.points.size()),int(cloth.edges.size()));
    if (ImGui::Button(u8"ウェイト自動生成"))
    {
        cloth.autoWeight(data.influence,offsets[cloth.mesh]);
        changed = true;
    }
    ImGui::SetItemTooltip(u8"腰を固定し、裾ほど自由にします。現在のスカートの塗りを置き換えます");
    ImGui::SameLine();
    if (ImGui::Button(u8"平滑化"))
    {
        cloth.smooth(data.influence,offsets[cloth.mesh]);
        changed = true;
    }
    ImGui::SetItemTooltip(u8"固定点を残して隣接する頂点の値を平均します");

    ImGui::Checkbox(u8"判定を表示",&showColliders);
    ImGui::SameLine();
    if (ImGui::SmallButton(u8"揺れをリセット")) cloth.reset();
    const auto& time = cloth.timing;
    if (time.count > 0)
    {
        ImGui::Text(u8"布 CPU  平均 %.3f / 最大 %.3f ms",time.average,time.peak);
        ImGui::SetItemTooltip(u8"直近 %d 回の布更新。法線再計算と描画は除外",time.count);
    }
    if (cloth.sitting) ImGui::Text(u8"座面に接触    %d 頂点",cloth.contacts);
    else ImGui::TextDisabled(u8"Sitting で座面が有効になります");

    const auto slider = [&](const char* label,float& value,float low,float high) {
        ImGui::SetNextItemWidth(-102);
        changed |= ImGui::SliderFloat(label,&value,low,high,"%.3f",ImGuiSliderFlags_AlwaysClamp);
    };
    slider(u8"重力",c.gravity,0,12);
    slider(u8"横風",c.wind,-12,12);
    slider(u8"減衰",c.damping,0,1);
    slider(u8"伸びやすさ",c.softness,0,1);
    if (ImGui::TreeNode(u8"衝突判定 (m)"))
    {
        slider(u8"太もも半径",c.thighRadius,.03f,.16f);
        slider(u8"すね半径",c.shinRadius,.02f,.12f);
        slider(u8"座面の高さ",c.seatHeight,-.20f,.05f);
        slider(u8"座面の前端",c.seatDepth,.10f,.50f);
        ImGui::TreePop();
    }
    return changed;
}

void PartEditor::drawColliders(DirectX::FXMMATRIX transform, DirectX::XMFLOAT4 viewport) const
{
    auto* draw = ImGui::GetForegroundDrawList();
    draw->PushClipRect({viewport.x,viewport.y},{viewport.x+viewport.z,viewport.y+viewport.w});
    const auto project = [&](aiVector3D p, ImVec2& screen) {
        const auto clip = XMVector4Transform(XMVectorSet(p.x,p.y,p.z,1),transform);
        const float w = XMVectorGetW(clip);
        if (w < .001f || XMVectorGetZ(clip) < 0) return false;
        screen.x = viewport.x+(.5f+.5f*XMVectorGetX(clip)/w)*viewport.z;
        screen.y = viewport.y+(.5f-.5f*XMVectorGetY(clip)/w)*viewport.w;
        return true;
    };
    const auto line = [&](aiVector3D a,aiVector3D b,ImU32 color) {
        ImVec2 start, end;
        if (project(a,start) && project(b,end)) draw->AddLine(start,end,color,1.5f);
    };
    for (const auto& leg : cloth.legs)
    {
        const auto color = IM_COL32(255,180,60,220);
        line(leg.start,leg.end,color);
        for (int i = 0; i < 3; ++i)
        {
            const aiVector3D center = leg.start+(leg.end-leg.start)*(.5f*i);
            ImVec2 screen;
            const auto clip = XMVector4Transform(XMVectorSet(center.x,center.y,center.z,1),transform);
            if (project(center,screen))
            {
                const auto column = XMMatrixTranspose(transform).r[0];
                const float scale = XMVectorGetX(XMVector3Length(column));
                const float pixels = leg.radius*scale*viewport.z*.5f/XMVectorGetW(clip);
                draw->AddCircle(screen,pixels,color,36,1.5f);
            }
        }
    }
    if (cloth.sitting)
    {
        const auto color = IM_COL32(74,236,224,235);
        const aiVector3D side(cloth.forward.z,0,-cloth.forward.x);
        const auto back = cloth.seat-cloth.forward*.22f;
        const auto front = cloth.seat+cloth.forward*data.cloth.seatDepth;
        for (int i = -3; i <= 3; ++i)
        {
            const auto shift = side*(i*.14f);
            line(back+shift,front+shift,color);
        }
        line(back-side*.42f,back+side*.42f,color);
        line(front-side*.42f,front+side*.42f,color);
    }
    draw->PopClipRect();
}

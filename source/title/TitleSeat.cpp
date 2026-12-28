#include "framework/main.h"
#include "title/TitleSeat.h"
#include "graphics/animation/animationModel.h"
#include "imgui/imgui.h"

void TitleSeat::bind(AnimationModel& model)
{
    const auto& scene = *model.skeletonScene();
    cloth.bind(scene);
    if (cloth.mesh < 0) return;

    std::vector<unsigned char> weights(scene.mMeshes[cloth.mesh]->mNumVertices);
    cloth.autoWeight(weights,0);
    for (auto& point : cloth.points)
        point.weight = weights[point.vertex]*.01f;
}

void TitleSeat::configure(const TitleSeatSettings& settings, FXMMATRIX trainWorld, CXMMATRIX heroineWorld)
{
    if (cloth.mesh < 0) return;
    auto& c = cloth.settings;
    if (c.enabled != settings.enabled) cloth.reset();
    c.enabled = settings.enabled;
    c.thighRadius = settings.thigh*.01f;
    c.shinRadius = settings.shin*.01f;
    c.gravity = settings.gravity;
    c.damping = settings.damping;
    c.softness = settings.softness;
    XMStoreFloat4x4(&world,heroineWorld);

    // train_inside.fbx の緑の座面 (Material.010) を計測。長辺が1の車両座標。
    // 車両の -X が通路側、+Z がベンチの長手方向。
    const auto toModel = trainWorld * XMMatrixInverse(nullptr,heroineWorld);
    const float scaleX = XMVectorGetX(XMVector3Length(trainWorld.r[0]));
    const float scaleY = XMVectorGetX(XMVector3Length(trainWorld.r[1]));
    const float scaleZ = XMVectorGetX(XMVector3Length(trainWorld.r[2]));
    const float height = settings.height*.01f/scaleY;
    const float front = settings.front*.01f/scaleX;
    const float side = settings.side*.01f/scaleZ;
    const auto local = [&](float x, float y, float z) {
        const auto v = XMVector3TransformCoord(XMVectorSet(x-front,y+height,z+side,1),toModel);
        return aiVector3D(XMVectorGetX(v),XMVectorGetY(v),XMVectorGetZ(v));
    };

    const auto lip = local(.072346f,-.069135f,-.113192f);
    const auto top = local(.077052f,-.066183f,-.113192f);
    const auto back = local(.121969f,-.068063f,-.113192f);
    const auto width = local(.077052f,-.066183f,.134602f)-top;
    cloth.panels = { {lip,top-lip,width}, {top,back-top,width} };
}

void TitleSeat::update(AnimationModel& model, float seconds)
{
    if (!cloth.settings.enabled || cloth.mesh < 0 || cloth.panels.empty()) return;
    aiVector3D hips, knees;
    model.fitSkirtLegs(cloth,hips,knees);
    cloth.sitting = true;
    model.useCloth(cloth,seconds);
}

void TitleSeat::drawEditor(TitleSeatSettings& settings, FXMMATRIX viewProjection)
{
    if (cloth.mesh < 0 || cloth.panels.empty())
    {
        ImGui::TextDisabled(u8"車両またはスカートを読み込めません");
        return;
    }
    ImGui::Checkbox(u8"スカート物理 (XPBD)",&settings.enabled);
    if (settings.enabled && cloth.settings.enabled && cloth.timing.count)
    {
        if (ImGui::Button(u8"補正前後を全画面で比較"))
        {
            comparing = true;
            XMStoreFloat4x4(&comparison.transform,XMLoadFloat4x4(&world)*viewProjection);
        }
        const auto& time = cloth.timing;
        ImGui::Text(u8"布 CPU  平均 %.3f / 最大 %.3f ms",time.average,time.peak);
        ImGui::SetItemTooltip(u8"直近 %d 回の布更新。法線再計算と描画は除外",time.count);
    }
    ImGui::Checkbox(u8"座面を表示",&showShape);
    ImGui::SameLine();
    ImGui::Checkbox(u8"脚を表示",&showLegs);
    ImGui::SeparatorText(u8"座面の位置 (cm)");
    const auto slider = [](const char* label, float& value, float low, float high) {
        ImGui::SliderFloat(label,&value,low,high,"%.2f",ImGuiSliderFlags_AlwaysClamp);
    };
    slider(u8"高さ",settings.height,-20,20);
    slider(u8"通路方向",settings.front,-30,30);
    slider(u8"ベンチ方向",settings.side,-200,200);
    ImGui::TextDisabled(u8"0 cm が車両モデルの実測位置です");
    if (ImGui::Button(u8"実測位置に戻す"))
        settings.height = settings.front = settings.side = 0;

    ImGui::SeparatorText(u8"脚と布");
    slider(u8"太もも半径 (cm)",settings.thigh,3,16);
    slider(u8"すね半径 (cm)",settings.shin,2,12);
    slider(u8"重力",settings.gravity,0,12);
    slider(u8"減衰",settings.damping,0,1);
    slider(u8"伸びやすさ",settings.softness,0,1);
    if (ImGui::Button(u8"揺れをリセット")) cloth.reset();
    ImGui::SameLine();
    if (ImGui::Button(u8"座面と布を初期化"))
    {
        settings = {};
        cloth.reset();
    }

    if (cloth.settings.enabled)
    {
        int before = 0, after = 0;
        for (const auto& point : cloth.points)
        {
            if (penetrating(point.target)) ++before;
            if (penetrating(point.position)) ++after;
        }
        ImGui::SeparatorText(u8"座面への貫通 (1 mm 超)");
        ImGui::Text(u8"補正前  %d    補正後  %d    全 %d 頂点",before,after,int(cloth.points.size()));
        ImGui::TextColored({.25f,.9f,.82f,1},u8"座面に接触  %d 頂点",cloth.contacts);
    }
    ImGui::TextWrapped(u8"水色は座面、黄色は前端。下の「設定を保存」で次回も使用できます。");
    drawShape(XMLoadFloat4x4(&world)*viewProjection);
}

bool TitleSeat::penetrating(const aiVector3D& point) const
{
    float level;
    return cloth.seatLevel(point,level) && point.y < level-.001f;
}

void TitleSeat::drawShape(FXMMATRIX transform) const
{
    auto* draw = ImGui::GetBackgroundDrawList();
    const auto size = ImGui::GetIO().DisplaySize;
    const auto project = [&](aiVector3D p, ImVec2& screen) {
        const auto clip = XMVector4Transform(XMVectorSet(p.x,p.y,p.z,1),transform);
        const float w = XMVectorGetW(clip);
        if (w < .001f || XMVectorGetZ(clip) < 0) return false;
        screen = {(.5f+.5f*XMVectorGetX(clip)/w)*size.x,(.5f-.5f*XMVectorGetY(clip)/w)*size.y};
        return true;
    };
    const auto line = [&](aiVector3D a,aiVector3D b,ImU32 color) {
        ImVec2 start,end;
        if (project(a,start) && project(b,end)) draw->AddLine(start,end,color,2);
    };
    if (showShape)
    {
        for (const auto& panel : cloth.panels)
        {
            const auto color = IM_COL32(63,235,217,210);
            line(panel.corner,panel.corner+panel.width,color);
            for (int i=0; i<=12; ++i)
            {
                const auto a = panel.corner + panel.width*(i/12.f);
                line(a,a+panel.depth,color);
            }
            const auto back = panel.corner+panel.depth;
            line(back,back+panel.width,color);
        }
        const auto& lip = cloth.panels.front();
        line(lip.corner,lip.corner+lip.width,IM_COL32(255,211,64,255));
    }
    if (showLegs && cloth.settings.enabled)
    {
        for (const auto& leg : cloth.legs)
        {
            const auto color = IM_COL32(255,157,62,225);
            line(leg.start,leg.end,color);
            for (int i=0; i<=2; ++i)
            {
                const auto center = leg.start+(leg.end-leg.start)*(.5f*i);
                ImVec2 at;
                if (!project(center,at)) continue;
                const auto clip = XMVector4Transform(XMVectorSet(center.x,center.y,center.z,1),transform);
                const float scale = XMVectorGetX(XMVector3Length(XMMatrixTranspose(transform).r[0]));
                draw->AddCircle(at,leg.radius*scale*size.x*.5f/XMVectorGetW(clip),color,36,1.5f);
            }
        }
    }
}

#include "framework/main.h"
#include "title/TitleSeat.h"
#include "graphics/renderer.h"
#include "graphics/animation/animationModel.h"
#include "imgui/imgui.h"
#include <algorithm>
#include <cstdio>

using Microsoft::WRL::ComPtr;

// 色と深度を複製して、比較用の描画が通常画面に残らないようにする。
bool TitleSeat::Comparison::prepare(ID3D11Texture2D* color, ID3D11Texture2D* z, unsigned vertexCount)
{
    D3D11_TEXTURE2D_DESC desc{}, depthDesc{};
    color->GetDesc(&desc);
    z->GetDesc(&depthDesc);
    if (vertices)
    {
        D3D11_TEXTURE2D_DESC old{};
        before->GetDesc(&old);
        D3D11_BUFFER_DESC buffer{};
        vertices->GetDesc(&buffer);
        if (old.Width == desc.Width && old.Height == desc.Height && old.Format == desc.Format
            && buffer.ByteWidth == vertexCount * sizeof(VERTEX_3D)) return true;
    }

    const auto saved = transform;
    *this = {};
    transform = saved;
    auto* device = Renderer::GetDevice();
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(device->CreateTexture2D(&desc,nullptr,&before)) ||
        FAILED(device->CreateTexture2D(&desc,nullptr,&after)) ||
        FAILED(device->CreateTexture2D(&depthDesc,nullptr,&depth))) return false;

    D3D11_DEPTH_STENCIL_VIEW_DESC view{};
    Renderer::depthTarget()->GetDesc(&view);
    if (FAILED(device->CreateRenderTargetView(before.Get(),nullptr,&target)) ||
        FAILED(device->CreateDepthStencilView(depth.Get(),&view,&depthView)) ||
        FAILED(device->CreateShaderResourceView(before.Get(),nullptr,&beforeView)) ||
        FAILED(device->CreateShaderResourceView(after.Get(),nullptr,&afterView))) return false;

    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = UINT(vertexCount * sizeof(VERTEX_3D));
    buffer.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    buffer.Usage = D3D11_USAGE_DYNAMIC;
    buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    return SUCCEEDED(device->CreateBuffer(&buffer,nullptr,&vertices));
}

bool TitleSeat::comparisonMenu(TitleSeatSettings& settings, FXMMATRIX viewProjection)
{
    if (!comparing || !cloth.settings.enabled || cloth.mesh < 0)
    {
        if (comparing) closeComparison();
        return false;
    }
    XMStoreFloat4x4(&comparison.transform,XMLoadFloat4x4(&world)*viewProjection);
    const auto size = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({0,0});
    ImGui::SetNextWindowSize({size.x,54});
    ImGui::Begin("##SeatCompare",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove);
    if (ImGui::Button(u8"設定へ戻る")) closeComparison();
    ImGui::SameLine();
    ImGui::Checkbox(u8"貫通点を表示",&showPoints);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(size.x*.18f);
    ImGui::SliderFloat(u8"座面 (cm)",&settings.height,-20,20,"%.2f",ImGuiSliderFlags_AlwaysClamp);
    ImGui::SameLine();
    if (ImGui::Button(u8"計測リセット")) cloth.timing = {};
    ImGui::End();
    return comparing;
}

static ComPtr<ID3D11Texture2D> textureOf(ID3D11View* view)
{
    ComPtr<ID3D11Resource> resource;
    view->GetResource(&resource);
    ComPtr<ID3D11Texture2D> texture;
    resource.As(&texture);
    return texture;
}

void TitleSeat::drawBefore(AnimationModel& model)
{
    comparison.captured = false;
    auto* context = Renderer::GetDeviceContext();
    ComPtr<ID3D11RenderTargetView> target;
    ComPtr<ID3D11DepthStencilView> depth;
    context->OMGetRenderTargets(1,&target,&depth);
    if (!target || !depth) return;
    const auto color = textureOf(target.Get());
    const auto z = textureOf(depth.Get());
    const auto& mesh = *model.skeletonScene()->mMeshes[cloth.mesh];
    if (!color || !z || !comparison.prepare(color.Get(),z.Get(),mesh.mNumVertices)) return;

    // 同じメッシュの上着はそのまま使い、布の頂点だけ元の位置と法線に戻す。
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(comparison.vertices.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) return;
    auto* data = static_cast<VERTEX_3D*>(mapped.pData);
    const auto& pose = model.deformedVertices(cloth.mesh);
    for (unsigned i = 0; i < mesh.mNumVertices; ++i)
    {
        const auto& p = pose[i].Position;
        const auto& n = pose[i].Normal;
        data[i].Position = {p.x,p.y,p.z};
        data[i].Normal = {n.x,n.y,n.z};
        data[i].Diffuse = {1,1,1,1};
        const auto uv = mesh.HasTextureCoords(0) ? mesh.mTextureCoords[0][i] : aiVector3D{};
        data[i].TexCoord = {uv.x,uv.y};
    }
    for (const auto& point : cloth.points)
    {
        const auto& p = point.target;
        const auto& n = point.originalNormal;
        data[point.vertex].Position = {p.x,p.y,p.z};
        data[point.vertex].Normal = {n.x,n.y,n.z};
    }
    context->Unmap(comparison.vertices.Get(),0);

    context->CopyResource(comparison.before.Get(),color.Get());
    context->CopyResource(comparison.depth.Get(),z.Get());
    context->OMSetRenderTargets(1,comparison.target.GetAddressOf(),comparison.depthView.Get());
    model.drawWithVertexBuffer(cloth.mesh,comparison.vertices.Get());
    context->OMSetRenderTargets(1,target.GetAddressOf(),depth.Get());
    comparison.captured = true;
}

void TitleSeat::drawAfter()
{
    auto* context = Renderer::GetDeviceContext();
    ComPtr<ID3D11RenderTargetView> target;
    context->OMGetRenderTargets(1,&target,nullptr);
    if (!comparison.captured || !target)
    {
        ImGui::GetForegroundDrawList()->AddText({20,70},IM_COL32_WHITE,u8"比較画像を作成できません");
        return;
    }
    context->CopyResource(comparison.after.Get(),textureOf(target.Get()).Get());
    drawPair();
}

void TitleSeat::drawPair() const
{
    auto* draw = ImGui::GetForegroundDrawList();
    const auto size = ImGui::GetIO().DisplaySize;
    const auto matrix = XMLoadFloat4x4(&comparison.transform);
    const auto project = [&](const aiVector3D& p) {
        const auto clip = XMVector3TransformCoord(XMVectorSet(p.x,p.y,p.z,1),matrix);
        return ImVec2((1+XMVectorGetX(clip))*size.x*.5f,(1-XMVectorGetY(clip))*size.y*.5f);
    };

    // 両方の裾が収まる共通の切り抜き範囲を求める。
    ImVec2 low = size, high{};
    for (const auto& point : cloth.points)
    {
        for (const auto& v : {point.target,point.position})
        {
            const auto p = project(v);
            low.x = std::min(low.x,p.x);
            low.y = std::min(low.y,p.y);
            high.x = std::max(high.x,p.x);
            high.y = std::max(high.y,p.y);
        }
    }

    const float width = size.x*.5f-30;
    const float height = size.y-224;
    if (height < 80 || width < 80) return;
    const float zoom = std::min({width/(high.x-low.x+32),height/(high.y-low.y+48),4.f});
    const float w = width/zoom, h = height/zoom;
    const float x = std::clamp((low.x+high.x-w)*.5f,0.f,std::max(0.f,size.x-w));
    const float y = std::clamp((low.y+high.y-h)*.5f,0.f,std::max(0.f,size.y-h));
    const auto red = IM_COL32(255,104,85,255);
    const auto green = IM_COL32(69,225,188,255);
    draw->AddRectFilled({0,54},size,IM_COL32(16,23,32,255));
    char label[200];
    for (int side = 0; side < 2; ++side)
    {
        const float left = 20 + side*size.x*.5f;
        const ImVec2 start{left,110}, end{left+width,110+height};
        auto* view = side ? comparison.afterView.Get() : comparison.beforeView.Get();
        draw->AddImage(reinterpret_cast<ImTextureID>(view),start,end,
            {x/size.x,y/size.y},{(x+w)/size.x,(y+h)/size.y});
        int count = 0;
        draw->PushClipRect(start,end);
        for (const auto& point : cloth.points)
        {
            const auto& v = side ? point.position : point.target;
            if (!penetrating(v)) continue;
            ++count;
            if (!showPoints) continue;
            const auto p = project(v);
            const ImVec2 at{left+(p.x-x)*zoom,110+(p.y-y)*zoom};
            draw->AddCircleFilled(at,4,IM_COL32(55,12,12,230));
            draw->AddCircleFilled(at,3,red);
        }
        draw->PopClipRect();
        const auto accent = side ? green : red;
        draw->AddRectFilled({left,68},{left+4,99},accent);
        draw->AddText(nullptr,23,{left+14,70},accent,side ? u8"補正後   /   XPBD + 衝突" : u8"補正前   /   アニメーション");
        snprintf(label,sizeof(label),u8"貫通  %d 点",count);
        draw->AddText(nullptr,21,{end.x-130,71},count ? red : green,label);
    }
    const auto& time = cloth.timing;
    snprintf(label,sizeof(label),u8"布 CPU     平均 %.3f ms      最大 %.3f ms      現在 %.3f ms",time.average,time.peak,time.current);
    draw->AddText(nullptr,22,{20,size.y-94},IM_COL32_WHITE,label);
    snprintf(label,sizeof(label),u8"直近 %d 回   /   今回 %d ステップ   /   %d 頂点   /   %d 辺   /   座面下 1 mm 超を集計",
        time.count,time.steps,int(cloth.points.size()),int(cloth.edges.size()));
    draw->AddText({20,size.y-47},IM_COL32(173,192,207,255),label);
    for (int i = 1; i < time.count; ++i)
    {
        const int index = (time.next+time.capacity-time.count+i)%time.capacity;
        const int prev = (index+time.capacity-1)%time.capacity;
        const float scale = 56/std::max(.001f,time.peak);
        const float step = size.x*.31f/time.capacity;
        const float at = size.x*.66f+i*step;
        draw->AddLine({at-step,size.y-24-time.samples[prev]*scale},{at,size.y-24-time.samples[index]*scale},green,2);
    }
}

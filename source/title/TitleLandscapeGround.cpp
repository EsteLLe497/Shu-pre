// =========================================================
// ファイルの情報[TitleLandscapeGround.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "title/TitleLandscapeGround.h"
#include "title/TitleLandscapeLayout.h"
#include "editor/graphicsLab/LabSurfaceTexture.h"

namespace
{
    void addPatch(std::vector<VERTEX_3D>& vertices, float x0, float x1, float z0, float z1,
        const XMFLOAT4& color)
    {
        // 区画はX=0で分かれている。車両・線路の下へ田畑を作らない。
        if (x1 <= 0) x1 = std::min(x1, -3.5f);
        else if (x0 >= 0) x0 = std::max(x0, 3.5f);
        if (x1 <= x0) return;
        constexpr float y = TitleLandscapeLayout::groundHeight;
        // 512mの区間に64回タイルし、ループ境界でも模様がつながる。
        const VERTEX_3D corners[] = {
            { { x0,y,z0 }, { 0,1,0 }, color, { x0/8,z0/8 } },
            { { x0,y,z1 }, { 0,1,0 }, color, { x0/8,z1/8 } },
            { { x1,y,z0 }, { 0,1,0 }, color, { x1/8,z0/8 } },
            { { x1,y,z1 }, { 0,1,0 }, color, { x1/8,z1/8 } }
        };
        for (const auto index : { 0,1,2,2,1,3 }) vertices.push_back(corners[index]);
    }
}

// =========================================================
// 地面は読み込み時だけ生成。毎フレームの頂点再生成・転送を避ける
// =========================================================
bool TitleLandscapeGround::init()
{
    std::vector<VERTEX_3D> data;
    data.reserve(3456);
    for (int row = 0; row < 16; ++row)
    {
        const float z = -256 + row * 32.0f;
        for (int column = 0; column < 12; ++column)
        {
            const float x = -300 + column * 50.0f;
            const float variation = static_cast<float>((row * 3 + column * 7) % 5) * 0.045f;
            const XMFLOAT4 crop{ 0.67f + variation, 0.84f + variation * 0.4f, 0.35f, 1 };
            const XMFLOAT4 path{ 0.53f, 0.43f, 0.25f, 1 };
            addPatch(data, x, x + 49.2f, z, z + 31.2f, crop);
            addPatch(data, x + 49.2f, x + 50, z, z + 32, path);
            addPatch(data, x, x + 49.2f, z + 31.2f, z + 32, path);
        }
    }
    auto* device = Renderer::GetDevice();
    D3D11_BUFFER_DESC description{};
    description.Usage = D3D11_USAGE_IMMUTABLE;
    description.ByteWidth = static_cast<UINT>(data.size() * sizeof(VERTEX_3D));
    description.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA initial{};
    initial.pSysMem = data.data();
    if (FAILED(device->CreateBuffer(&description, &initial, vertices.GetAddressOf()))) return false;
    vertexCount = static_cast<UINT>(data.size());
    Renderer::CreateVertexShader(vertexShader.GetAddressOf(), layout.GetAddressOf(), "shader/litTextureVS.cso");
    Renderer::CreatePixelShader(pixelShader.GetAddressOf(), "shader/litTexturePS.cso");
    // 本編の地形と同様、背景シェーダーへ元の色値を渡す。
    LabSurfaceTexture::load(device, Renderer::GetDeviceContext(), L"asset/texture/terrain/grass.jpg", false, grassTexture.GetAddressOf());
    return vertexShader && pixelShader && layout;
}

void TitleLandscapeGround::shutdown()
{
    vertices.Reset();
    layout.Reset();
    vertexShader.Reset();
    pixelShader.Reset();
    grassTexture.Reset();
    vertexCount = 0;
}

// =========================================================
// 地面も家や草と同じ距離だけ流し、足元が滑るような速度差を防ぐ
// =========================================================
void TitleLandscapeGround::draw(float travel)
{
    if (!vertices || !vertexShader || !pixelShader || !layout) return;
    auto* context = Renderer::GetDeviceContext();
    context->IASetInputLayout(layout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vertexShader.Get(), nullptr, 0);
    context->PSSetShader(pixelShader.Get(), nullptr, 0);
    const UINT stride = sizeof(VERTEX_3D), offset = 0;
    context->IASetVertexBuffers(0, 1, vertices.GetAddressOf(), &stride, &offset);
    MATERIAL material{};
    material.Diffuse = material.Ambient = { 1,1,1,1 };
    material.TextureEnable = grassTexture != nullptr;
    Renderer::SetMaterial(material);
    context->PSSetShaderResources(0, 1, grassTexture.GetAddressOf());
    for (int repeat = -1; repeat <= 2; ++repeat)
    {
        Renderer::SetWorldMatrix(XMMatrixTranslation(0, 0, repeat * TitleLandscapeLayout::loopLength - travel));
        context->Draw(vertexCount, 0);
    }
}

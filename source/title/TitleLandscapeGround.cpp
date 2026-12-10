// =========================================================
// ファイルの情報[TitleLandscapeGround.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "graphics/WaterDetailTexture.h"
#include "title/TitleLandscapeGround.h"
#include "title/TitleLandscapeLayout.h"
#include "editor/graphicsLab/LabSurfaceTexture.h"
#include <cmath>
#include <d3dcompiler.h>

#pragma comment(lib, "d3dcompiler.lib")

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
    initCoast();
    return vertexShader && pixelShader && layout && initRoute();
}

void TitleLandscapeGround::shutdown()
{
    vertices.Reset();
    layout.Reset();
    vertexShader.Reset();
    pixelShader.Reset();
    grassTexture.Reset();
    routeVertices.Reset();
    routeShader.Reset();
    coastVertex.Reset();
    coastPixel.Reset();
    coastDetail.Reset();
    coastSampler.Reset();
    twoSided.Reset();
    vertexCount = 0;
    lakeVertexCount = 0;
}

void TitleLandscapeGround::initCoast()
{
    auto* device = Renderer::GetDevice();
    Microsoft::WRL::ComPtr<ID3DBlob> shader, diagnostics;
    const auto compile = [&](const char* entry, const char* profile)
    {
        const auto result = D3DCompileFromFile(L"shader/TitleCoast.hlsl", nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
            entry, profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
            shader.ReleaseAndGetAddressOf(), diagnostics.ReleaseAndGetAddressOf());
        if (FAILED(result) && diagnostics)
            OutputDebugStringA(static_cast<const char*>(diagnostics->GetBufferPointer()));
        return SUCCEEDED(result);
    };
    if (compile("coastVS", "vs_5_0"))
        device->CreateVertexShader(shader->GetBufferPointer(), shader->GetBufferSize(), nullptr, coastVertex.GetAddressOf());
    if (compile("coastPS", "ps_5_0"))
        device->CreatePixelShader(shader->GetBufferPointer(), shader->GetBufferSize(), nullptr, coastPixel.GetAddressOf());
    if (!coastVertex || !coastPixel) return;

    coastDetail = WaterDetailTexture::create(*device);
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_ANISOTROPIC;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sampler.MaxAnisotropy = 8;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    device->CreateSamplerState(&sampler, coastSampler.GetAddressOf());
}

bool TitleLandscapeGround::drawCoast(float travel)
{
    if (!coastReady()) return false;
    auto* context = Renderer::GetDeviceContext();
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> previous;
    context->RSGetState(previous.GetAddressOf());
    context->RSSetState(twoSided.Get());
    MATERIAL material{};
    material.Emission.x = travel;
    Renderer::SetMaterial(material);
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(coastVertex.Get(), nullptr, 0);
    context->PSSetShader(coastPixel.Get(), nullptr, 0);
    context->PSSetShaderResources(7, 1, coastDetail.GetAddressOf());
    context->PSSetSamplers(3, 1, coastSampler.GetAddressOf());
    context->Draw(3, 0);
    ID3D11ShaderResourceView* noDetail = nullptr;
    ID3D11SamplerState* noSampler = nullptr;
    context->PSSetShaderResources(7, 1, &noDetail);
    context->PSSetSamplers(3, 1, &noSampler);
    context->RSSetState(previous.Get());
    return true;
}

bool TitleLandscapeGround::initRoute()
{
    std::vector<VERTEX_3D> data;
    // 湖面、土手、対岸の区別と、水際からの距離を頂点に持たせる。
    const auto quad = [&](const XMFLOAT3& a, const XMFLOAT3& b, const XMFLOAT3& c, const XMFLOAT3& d,
        float surface = 0, float inner = 0, float outer = 0)
    {
        const VERTEX_3D corners[] = {
            { a,{ 0,1,0 },{ 1,1,1,1 },{ inner,surface } },
            { b,{ 0,1,0 },{ 1,1,1,1 },{ inner,surface } },
            { c,{ 0,1,0 },{ 1,1,1,1 },{ outer,surface } },
            { d,{ 0,1,0 },{ 1,1,1,1 },{ outer,surface } }
        };
        for (const auto index : { 0,1,2,2,1,3 }) data.push_back(corners[index]);
    };
    constexpr float waterHeight = -0.78f;
    constexpr int front = -480, back = 576, step = 8;
    const auto shoreline = [](float z)
    {
        return 225.0f + 9.0f * std::sin(z * 0.026f) + 5.0f * std::sin(z * 0.069f + 1.3f);
    };
    const auto addTree = [&](const XMFLOAT3& base, float height, float width, float angle)
    {
        // 遠景の樹冠を低ポリゴンで作り、岸と同じ頂点バッファにまとめる。
        constexpr int sides = 6;
        XMFLOAT3 lower[sides], upper[sides];
        const XMFLOAT3 top{ base.x + 0.24f * width, base.y + height, base.z };
        for (int i = 0; i < sides; ++i)
        {
            const float yaw = angle + i * XM_2PI / sides;
            const float radius = width * (0.86f + 0.14f * std::sin(i * 3.1f + angle));
            const float x = std::cos(yaw) * radius, z = std::sin(yaw) * radius;
            lower[i] = { base.x + x * 0.53f, base.y - 0.35f, base.z + z * 0.60f };
            upper[i] = { base.x + x, base.y + height * (0.51f + 0.11f * std::sin(i * 2.4f + angle)), base.z + z };
        }
        for (int i = 0; i < sides; ++i)
        {
            const int next = (i + 1) % sides;
            const float tint = 0.61f + 0.17f * std::sin(angle + i * XM_2PI / sides);
            const XMFLOAT4 shade{ 0.108f * tint,0.169f * tint,0.076f * tint,1 };
            const XMFLOAT4 light{ shade.x * 1.27f,shade.y * 1.20f,shade.z * 1.18f,1 };
            for (const auto& point : { lower[i],lower[next],upper[i],upper[i],lower[next],upper[next] })
                data.push_back({ point,{ 0,1,0 },shade,{ 0,3 } });
            for (const auto& point : { upper[i],upper[next],top })
                data.push_back({ point,{ 0,1,0 },light,{ 0,3 } });
        }
    };
    for (float side : { -1.0f, 1.0f })
    {
        quad({ side*4,-0.55f,front },{ side*4,-0.55f,back },{ side*12,waterHeight,front },{ side*12,waterHeight,back });
        for (int row = front; row < back; row += step)
        {
            const float z0 = static_cast<float>(row), z1 = z0 + step;
            const float x0 = shoreline(z0), x1 = shoreline(z1);
            const XMFLOAT3 coast0{ side*x0,waterHeight,z0 }, coast1{ side*x1,waterHeight,z1 };
            const XMFLOAT3 bluff0{ side*(x0+21),4 + 2.3f * std::sin(z0 * 0.055f),z0 };
            const XMFLOAT3 bluff1{ side*(x1+21),4 + 2.3f * std::sin(z1 * 0.055f),z1 };
            quad({ side*12,waterHeight,z0 },{ side*12,waterHeight,z1 },coast0,coast1,1);
            quad(coast0,coast1,bluff0,bluff1,2,0,21);
            quad(bluff0,bluff1,{ side*390,9,z0 },{ side*390,9,z1 },2,21,165);
            const float cluster = std::sin(z0 * 0.039f) + 0.55f * std::sin(z0 * 0.091f + side);
            if (cluster > -0.20f)
            {
                const float shape = std::sin(z0 * 0.27f + side);
                addTree(bluff0, 4.4f + 1.6f * shape, 2.0f + 0.70f * shape, z0 * 0.57f);
                if (cluster > 0.55f)
                {
                    const XMFLOAT3 edge{ side*(x0+12),waterHeight + (bluff0.y - waterHeight) * (12.0f / 21),z0 };
                    addTree(edge, 2.4f - 0.68f * shape, 1.45f - 0.45f * shape, z0 * 0.33f);
                }
            }
        }
    }
    lakeVertexCount = static_cast<unsigned int>(data.size());
    for (float side : { -1.0f, 1.0f })
        quad({ side*6,-3,-100 },{ side*6,12,-100 },{ side*6,-3,100 },{ side*6,12,100 });
    for (float side : { -1.0f, 1.0f })
        quad({ side*3.85f,-3,-100 },{ side*3.85f,12,-100 },{ side*3.85f,-3,100 },{ side*3.85f,12,100 });

    auto* device = Renderer::GetDevice();
    D3D11_BUFFER_DESC buffer{};
    buffer.Usage = D3D11_USAGE_IMMUTABLE;
    buffer.ByteWidth = static_cast<UINT>(data.size() * sizeof(VERTEX_3D));
    buffer.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA initial{};
    initial.pSysMem = data.data();
    if (FAILED(device->CreateBuffer(&buffer, &initial, routeVertices.GetAddressOf()))) return false;
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    if (FAILED(device->CreateRasterizerState(&raster, twoSided.GetAddressOf()))) return false;
    Renderer::CreatePixelShader(routeShader.GetAddressOf(), "shader/TitleRoutePS.cso");
    return routeShader != nullptr;
}

void TitleLandscapeGround::drawRoute(unsigned int first, unsigned int count, float effect, float travel, float opacity)
{
    if (!routeVertices || !routeShader || !vertexShader || !layout || !twoSided) return;
    auto* context = Renderer::GetDeviceContext();
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> previous;
    context->RSGetState(previous.GetAddressOf());
    context->RSSetState(twoSided.Get());
    Renderer::SetDepthEnable(effect != 2);
    context->IASetInputLayout(layout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vertexShader.Get(), nullptr, 0);
    context->PSSetShader(routeShader.Get(), nullptr, 0);
    const UINT stride = sizeof(VERTEX_3D), offset = 0;
    context->IASetVertexBuffers(0, 1, routeVertices.GetAddressOf(), &stride, &offset);
    MATERIAL material{};
    material.Diffuse = { 1,1,1,1 };
    material.Emission = { effect,travel,opacity,0 };
    Renderer::SetMaterial(material);
    Renderer::SetWorldMatrix(effect == 0 ? XMMatrixTranslation(0, 0, -travel) : XMMatrixIdentity());
    context->Draw(count, first);
    Renderer::SetDepthEnable(true);
    context->RSSetState(previous.Get());
}

void TitleLandscapeGround::drawLake(float shoreTravel) { drawRoute(0, lakeVertexCount, 0, shoreTravel, 1); }
void TitleLandscapeGround::drawTunnel(float front, float travel) { drawRoute(lakeVertexCount, 12, 1, travel, front); }
void TitleLandscapeGround::drawExitLight(float opacity) { drawRoute(lakeVertexCount + 12, 12, 2, 0, opacity); }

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

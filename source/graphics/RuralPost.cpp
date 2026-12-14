// =========================================================
// ファイルの情報[RuralPost.cpp]
//
// 制作者:ozawa souma        日付:2026/11/29
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "graphics/RuralPost.h"
#include "framework/RuntimeProfiler.h"
#include "graphics/RuralShadow.h"

#include <d3dcompiler.h>
#include <wrl/client.h>

#pragma comment(lib, "d3dcompiler.lib")

namespace
{
    using Microsoft::WRL::ComPtr;
    constexpr UINT sceneSlot = 11, lightingSlot = 12;
    constexpr UINT depthSlot = 15, groveSlot = 16, aoSlot = 17, bloomSlot = 18;
    constexpr UINT shadowSamplerSlot = 4, postSamplerSlot = 5;

    struct Image
    {
        ComPtr<ID3D11RenderTargetView> target;
        ComPtr<ID3D11ShaderResourceView> view;
    };

    struct Resources
    {
        Image scene, grove, ao, filteredAo, bloom;
        ComPtr<ID3D11Buffer> lighting;
        ComPtr<ID3D11VertexShader> screen;
        ComPtr<ID3D11PixelShader> shafts, shrineShafts, occlusion, blur, highlights, compose;
        ComPtr<ID3D11SamplerState> sampler;
        ComPtr<ID3D11RasterizerState> rasterizer;
    };
    Resources resources;
    LabLightingFrame frame{};
    bool tried = false, active = false, useFixedShafts = false;

    bool createImage(Image& image, UINT width, UINT height, DXGI_FORMAT format, bool mipmaps = false)
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = mipmaps ? 6 : 1;
        desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = format;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags = mipmaps ? D3D11_RESOURCE_MISC_GENERATE_MIPS : 0;
        auto* device = Renderer::GetDevice();
        ComPtr<ID3D11Texture2D> texture;
        D3D11_RENDER_TARGET_VIEW_DESC target{};
        target.Format = format;
        target.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        return SUCCEEDED(device->CreateTexture2D(&desc, nullptr, texture.GetAddressOf()))
            && SUCCEEDED(device->CreateRenderTargetView(texture.Get(), &target, image.target.GetAddressOf()))
            && SUCCEEDED(device->CreateShaderResourceView(texture.Get(), nullptr, image.view.GetAddressOf()));
    }

    bool compile(const char* entry, const char* type, ID3DBlob** shader)
    {
        ComPtr<ID3DBlob> errors;
        const HRESULT result = D3DCompileFromFile(L"shader/GraphicsLab.hlsl", nullptr,
            D3D_COMPILE_STANDARD_FILE_INCLUDE, entry, type, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, shader,
            errors.GetAddressOf());
        if (FAILED(result) && errors) OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
        return SUCCEEDED(result);
    }

    bool initialize()
    {
        if (tried) return resources.lighting != nullptr;
        tried = true;
        auto* device = Renderer::GetDevice();
        Resources pending;
        // 本編の描画サイズに合わせて後処理用の描画先を確保する。 担当:ozawa souma  日付:2026/12/01
        const UINT width = renderWidth(), height = renderHeight();
        if (!createImage(pending.scene, width, height, DXGI_FORMAT_R16G16B16A16_FLOAT)
            || !createImage(pending.grove, width/2, height/2, DXGI_FORMAT_R16G16B16A16_FLOAT)
            || !createImage(pending.ao, width/2, height/2, DXGI_FORMAT_R16G16_FLOAT)
            || !createImage(pending.filteredAo, width/2, height/2, DXGI_FORMAT_R16G16_FLOAT)
            || !createImage(pending.bloom, width/2, height/2, DXGI_FORMAT_R16G16B16A16_FLOAT, true))
            return false;

        // Lab の後処理と同じエントリーポイントを使い、別々に結果が変わらないようにする。
        ComPtr<ID3DBlob> shader;
        if (!compile("screenVS", "vs_5_0", shader.GetAddressOf())
            || FAILED(device->CreateVertexShader(shader->GetBufferPointer(), shader->GetBufferSize(), nullptr,
                pending.screen.GetAddressOf())))
            return false;
        const auto pixel = [&](const char* name, ComPtr<ID3D11PixelShader>& target) {
            return compile(name, "ps_5_0", shader.ReleaseAndGetAddressOf())
                && SUCCEEDED(device->CreatePixelShader(shader->GetBufferPointer(), shader->GetBufferSize(),
                    nullptr, target.GetAddressOf()));
        };
        if (!pixel("grovePS", pending.shafts) || !pixel("ssaoPS", pending.occlusion)
            || !pixel("aoBlurPS", pending.blur) || !pixel("bloomPrefilterPS", pending.highlights)
            || !pixel("postPS", pending.compose))
            return false;

        // Use the existing volumetric pass as a fallback if the prototype shader cannot load. 担当:ozawa souma  日付:2026/12/01
        pixel("shrineGrovePS", pending.shrineShafts);

        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler.MaxAnisotropy = 1;
        sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
        sampler.MaxLOD = D3D11_FLOAT32_MAX;
        D3D11_RASTERIZER_DESC rasterizer{};
        rasterizer.FillMode = D3D11_FILL_SOLID;
        rasterizer.CullMode = D3D11_CULL_NONE;
        rasterizer.DepthClipEnable = TRUE;
        D3D11_BUFFER_DESC buffer{};
        buffer.ByteWidth = sizeof(LabLightingFrame);
        buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (FAILED(device->CreateSamplerState(&sampler, pending.sampler.GetAddressOf()))
            || FAILED(device->CreateRasterizerState(&rasterizer, pending.rasterizer.GetAddressOf()))
            || FAILED(device->CreateBuffer(&buffer, nullptr, pending.lighting.GetAddressOf())))
            return false;

        resources = std::move(pending);
        return true;
    }

    void upload()
    {
        auto* context = Renderer::GetDeviceContext();
        context->UpdateSubresource(resources.lighting.Get(), 0, nullptr, &frame, 0, 0);
        context->PSSetConstantBuffers(lightingSlot, 1, resources.lighting.GetAddressOf());
    }
}

LabLightingFrame* RuralPost::begin(const LabLightSettings& settings, const XMFLOAT4& sun,
    float summerSun, float townAtmosphere, float clearSummerSky, bool nightSkyEnabled)
{
    if (!initialize()) return nullptr;
    frame = makeLabLightingFrame(settings);
    // 位置のある太陽と時間帯は本編で管理し、Lab の照明値を日中に使う。
    frame.fog.z = -1.0f;
    frame.fogColor.w = clearSummerSky * sun.w;
    frame.sunDirection = sun;
    frame.nightSkyEnabled = nightSkyEnabled ? 1.0f : 0.0f;
    frame.sunColor.w *= sun.w * summerSun;
    frame.groveLight.x = settings.groveRays ? settings.groveStrength * sun.w : 0.0f;
    frame.grade.x *= townAtmosphere;
    frame.grade.y *= townAtmosphere;
    frame.grade.z *= townAtmosphere;
    auto* context = Renderer::GetDeviceContext();
    context->OMSetRenderTargets(1, resources.scene.target.GetAddressOf(), Renderer::depthTarget());
    const float clear[] = {0.16f, 0.33f, 0.58f, 1.0f};
    context->ClearRenderTargetView(resources.scene.target.Get(), clear);
    upload();
    active = true;
    return &frame;
}

void RuralPost::bindCamera(FXMMATRIX view, CXMMATRIX projection, bool fixedShafts)
{
    if (!active) return;
    useFixedShafts = fixedShafts && resources.shrineShafts != nullptr;
    const XMMATRIX viewProjection = view * projection;
    XMStoreFloat4x4(&frame.viewProjection, XMMatrixTranspose(viewProjection));
    XMStoreFloat4x4(&frame.inverseViewProjection, XMMatrixTranspose(XMMatrixInverse(nullptr, viewProjection)));
    const float a = XMVectorGetZ(projection.r[2]), b = XMVectorGetZ(projection.r[3]);
    frame.groveLight.z = -b / a;
    frame.groveLight.w = -b / (a - 1.0f);
    if (frame.shadow.x <= 0.0f) frame.groveLight.x = 0.0f;
    upload();
}

void RuralPost::compose()
{
    if (!active) return;
    active = false;
    auto* context = Renderer::GetDeviceContext();
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11RasterizerState> rasterizer;
    ComPtr<ID3D11SamplerState> shadowSampler, postSampler;
    float blendFactor[4]{};
    UINT sampleMask = 0;
    context->OMGetBlendState(blend.GetAddressOf(), blendFactor, &sampleMask);
    context->RSGetState(rasterizer.GetAddressOf());
    context->PSGetSamplers(shadowSamplerSlot, 1, shadowSampler.GetAddressOf());
    context->PSGetSamplers(postSamplerSlot, 1, postSampler.GetAddressOf());
    context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
    context->RSSetState(resources.rasterizer.Get());
    context->PSSetSamplers(postSamplerSlot, 1, resources.sampler.GetAddressOf());
    ID3D11SamplerState* comparison = RuralShadow::sampler();
    if (comparison) context->PSSetSamplers(shadowSamplerSlot, 1, &comparison);
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(resources.screen.Get(), nullptr, 0);

    const auto draw = [&](ID3D11PixelShader* shader, ID3D11RenderTargetView* target, bool reduced) {
        const D3D11_VIEWPORT viewport{0, 0, float(renderWidth() / (reduced ? 2 : 1)),
            float(renderHeight() / (reduced ? 2 : 1)), 0, 1};
        context->RSSetViewports(1, &viewport);
        context->OMSetRenderTargets(1, &target, nullptr);
        context->PSSetShader(shader, nullptr, 0);
        context->Draw(3, 0);
    };
    context->OMSetRenderTargets(0, nullptr, nullptr);
    auto* depth = Renderer::sceneDepth();
    context->PSSetShaderResources(depthSlot, 1, &depth);
    context->PSSetShaderResources(sceneSlot, 1, resources.scene.view.GetAddressOf());
    if (frame.groveLight.x > 0.0f)
    {
        RuntimeProfiler::beginPass(RuntimeProfiler::Pass::shafts);
        draw(useFixedShafts ? resources.shrineShafts.Get() : resources.shafts.Get(), resources.grove.target.Get(), true);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->PSSetShaderResources(groveSlot, 1, resources.grove.view.GetAddressOf());
    }
    if (frame.ao.w > 0.5f)
    {
        RuntimeProfiler::beginPass(RuntimeProfiler::Pass::occlusion);
        draw(resources.occlusion.Get(), resources.ao.target.Get(), true);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->PSSetShaderResources(aoSlot, 1, resources.ao.view.GetAddressOf());
        draw(resources.blur.Get(), resources.filteredAo.target.Get(), true);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->PSSetShaderResources(aoSlot, 1, resources.filteredAo.view.GetAddressOf());
    }
    if (frame.bloom.w > 0.5f)
    {
        RuntimeProfiler::beginPass(RuntimeProfiler::Pass::bloom);
        draw(resources.highlights.Get(), resources.bloom.target.Get(), true);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->GenerateMips(resources.bloom.view.Get());
        context->PSSetShaderResources(bloomSlot, 1, resources.bloom.view.GetAddressOf());
    }
    RuntimeProfiler::beginPass(RuntimeProfiler::Pass::post);
    draw(resources.compose.Get(), Renderer::backBuffer(), false);
    // 後処理を終えてから、元のターゲットと深度に戻して UI を描く。
    ID3D11ShaderResourceView* empty[4]{};
    context->PSSetShaderResources(depthSlot, 4, empty);
    context->PSSetShaderResources(sceneSlot, 1, empty);
    ID3D11Buffer* noFrame = nullptr;
    context->PSSetConstantBuffers(lightingSlot, 1, &noFrame);
    auto* back = Renderer::backBuffer();
    context->OMSetRenderTargets(1, &back, Renderer::depthTarget());
    context->OMSetBlendState(blend.Get(), blendFactor, sampleMask);
    context->RSSetState(rasterizer.Get());
    context->PSSetSamplers(shadowSamplerSlot, 1, shadowSampler.GetAddressOf());
    context->PSSetSamplers(postSamplerSlot, 1, postSampler.GetAddressOf());
}

void RuralPost::reset()
{
    resources = {};
    active = tried = false;
}

// =========================================================
// ファイルの情報[RuralShadow.cpp]
//
// 制作者:ozawa souma        日付:2026/11/29
// =========================================================
#include "main.h"
#include "renderer.h"
#include "RuralShadow.h"
#include "SceneEditor.h"
#include "Scenery.h"

#include <cmath>
#include <d3dcompiler.h>
#include <wrl/client.h>

#pragma comment(lib, "d3dcompiler.lib")

namespace
{
    using Microsoft::WRL::ComPtr;

    constexpr UINT resolution = 3072;
    constexpr float halfExtent = 38.0f;
    constexpr float lightDistance = 80.0f;
    constexpr float farPlane = 160.0f;
    constexpr UINT lightingSlot = 12;
    constexpr UINT mapSlot = 10;
    constexpr UINT samplerSlot = 7;

    struct Lighting
    {
        // LabLighting.hlsli の配置に合わせる。散策マップでは影の設定と行列のみを使う。
        XMFLOAT4 unusedBeforeShadow[5]{};
        XMFLOAT4 shadow{};
        XMFLOAT4 unusedPostSettings{};
        XMFLOAT4X4 viewProjection{};
        XMFLOAT4 unusedLabSettings[14]{};
    };
    static_assert(sizeof(Lighting) == 400);

    struct Resources
    {
        ComPtr<ID3D11DepthStencilView> depth;
        ComPtr<ID3D11ShaderResourceView> map;
        ComPtr<ID3D11SamplerState> sampler;
        ComPtr<ID3D11RasterizerState> rasterizer;
        ComPtr<ID3D11PixelShader> alphaCutout;
        ComPtr<ID3D11Buffer> lighting;
    };

    Resources resources;
    bool initializationAttempted = false;

    bool initialize()
    {
        if (initializationAttempted) return resources.lighting != nullptr;
        initializationAttempted = true;
        auto* device = Renderer::GetDevice();
        Resources next;
        ComPtr<ID3DBlob> shader;
        if (FAILED(D3DReadFileToBlob(L"shader/RuralShadowPS.cso", shader.GetAddressOf()))
            || FAILED(device->CreatePixelShader(shader->GetBufferPointer(), shader->GetBufferSize(), nullptr,
                next.alphaCutout.GetAddressOf())))
            return false;

        D3D11_TEXTURE2D_DESC textureDesc{};
        textureDesc.Width = resolution;
        textureDesc.Height = resolution;
        textureDesc.MipLevels = 1;
        textureDesc.ArraySize = 1;
        textureDesc.Format = DXGI_FORMAT_R32_TYPELESS;
        textureDesc.SampleDesc.Count = 1;
        textureDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> texture;
        if (FAILED(device->CreateTexture2D(&textureDesc, nullptr, texture.GetAddressOf()))) return false;

        D3D11_DEPTH_STENCIL_VIEW_DESC depthDesc{};
        depthDesc.Format = DXGI_FORMAT_D32_FLOAT;
        depthDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        if (FAILED(device->CreateDepthStencilView(texture.Get(), &depthDesc, next.depth.GetAddressOf()))) return false;

        D3D11_SHADER_RESOURCE_VIEW_DESC mapDesc{};
        mapDesc.Format = DXGI_FORMAT_R32_FLOAT;
        mapDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        mapDesc.Texture2D.MipLevels = 1;
        if (FAILED(device->CreateShaderResourceView(texture.Get(), &mapDesc, next.map.GetAddressOf()))) return false;

        D3D11_SAMPLER_DESC samplerDesc{};
        samplerDesc.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        samplerDesc.AddressU = samplerDesc.AddressV = samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
        for (float& channel : samplerDesc.BorderColor) channel = 1.0f;
        samplerDesc.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
        samplerDesc.MaxAnisotropy = 1;
        samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(device->CreateSamplerState(&samplerDesc, next.sampler.GetAddressOf()))) return false;

        D3D11_RASTERIZER_DESC rasterDesc{};
        rasterDesc.FillMode = D3D11_FILL_SOLID;
        rasterDesc.CullMode = D3D11_CULL_NONE;
        rasterDesc.DepthBias = 40;
        rasterDesc.SlopeScaledDepthBias = 1.25f;
        rasterDesc.DepthBiasClamp = 0.00050f;
        rasterDesc.DepthClipEnable = TRUE;
        if (FAILED(device->CreateRasterizerState(&rasterDesc, next.rasterizer.GetAddressOf()))) return false;

        D3D11_BUFFER_DESC bufferDesc{};
        bufferDesc.ByteWidth = sizeof(Lighting);
        bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (FAILED(device->CreateBuffer(&bufferDesc, nullptr, next.lighting.GetAddressOf()))) return false;

        resources = next;
        return true;
    }
}

void RuralShadow::draw(const Vector3& eye, const XMFLOAT4& sun, FXMMATRIX view, CXMMATRIX projection,
    const LabLightSettings& settings, LabLightingFrame* frame)
{
    if (!settings.sunEnabled || settings.sunPower <= 0.0f || settings.shadowStrength <= 0.0f
        || sun.y <= 0.06f || sun.w <= 0.05f || !initialize()) return;

    const XMVECTOR center = XMVectorSet(eye.x, eye.y, eye.z, 1.0f);
    const XMVECTOR direction = XMLoadFloat4(&sun);
    const XMVECTOR up = sun.y > 0.98f ? XMVectorSet(0, 0, 1, 0) : XMVectorSet(0, 1, 0, 0);
    const XMMATRIX lightView = XMMatrixLookAtLH(center + direction * lightDistance, center, up);

    // 光源空間の原点を画素に合わせ、歩いたときに木漏れ日の輪郭が泳ぐのを抑える。
    const float texel = 2.0f * halfExtent / resolution;
    const auto snap = [texel](float value) { return value - std::round(value / texel) * texel; };
    const float x = snap(XMVectorGetX(lightView.r[3]));
    const float y = snap(XMVectorGetY(lightView.r[3]));
    const XMMATRIX lightProjection = XMMatrixOrthographicOffCenterLH(
        x - halfExtent, x + halfExtent, y - halfExtent, y + halfExtent, 0.0f, farPlane);
    const BoundingOrientedBox lightBounds({ x, y, farPlane * 0.5f },
        { halfExtent, halfExtent, farPlane * 0.5f }, { 0, 0, 0, 1 });
    BoundingOrientedBox casters;
    lightBounds.Transform(casters, XMMatrixInverse(nullptr, lightView));

    auto* context = Renderer::GetDeviceContext();
    ComPtr<ID3D11RasterizerState> previousRasterizer;
    ComPtr<ID3D11DepthStencilState> previousDepth;
    ComPtr<ID3D11RenderTargetView> previousTarget;
    ComPtr<ID3D11DepthStencilView> previousDepthTarget;
    D3D11_VIEWPORT previousViewport{};
    UINT viewportCount = 1, stencil = 0;
    context->RSGetViewports(&viewportCount, &previousViewport);
    context->RSGetState(previousRasterizer.GetAddressOf());
    context->OMGetDepthStencilState(previousDepth.GetAddressOf(), &stencil);
    context->OMGetRenderTargets(1, previousTarget.GetAddressOf(), previousDepthTarget.GetAddressOf());

    const D3D11_VIEWPORT viewport{ 0, 0, float(resolution), float(resolution), 0, 1 };
    context->RSSetViewports(1, &viewport);
    context->RSSetState(resources.rasterizer.Get());
    context->OMSetRenderTargets(0, nullptr, resources.depth.Get());
    context->ClearDepthStencilView(resources.depth.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
    Renderer::SetDepthEnable(true);
    Renderer::SetViewMatrix(lightView);
    Renderer::SetProjectionMatrix(lightProjection);
    Scenery::beginShadow(casters, resources.alphaCutout.Get());
    SceneEditor::drawShadowCasters();
    Scenery::endShadow();

    context->OMSetRenderTargets(1, previousTarget.GetAddressOf(), previousDepthTarget.Get());
    context->OMSetDepthStencilState(previousDepth.Get(), stencil);
    context->RSSetState(previousRasterizer.Get());
    context->RSSetViewports(viewportCount, &previousViewport);
    Renderer::SetViewMatrix(view);
    Renderer::SetProjectionMatrix(projection);

    const XMFLOAT3 shadow{settings.shadowStrength * sun.w, settings.shadowSoftness / resolution, 0.00013f};
    const XMMATRIX viewProjection = XMMatrixTranspose(lightView * lightProjection);
    if (frame)
    {
        frame->shadow = shadow;
        XMStoreFloat4x4(&frame->sunViewProjection, viewProjection);
    }
    else
    {
        Lighting lighting{};
        lighting.shadow = {shadow.x, shadow.y, shadow.z, 0.0f};
        XMStoreFloat4x4(&lighting.viewProjection, viewProjection);
        context->UpdateSubresource(resources.lighting.Get(), 0, nullptr, &lighting, 0, 0);
        context->PSSetConstantBuffers(lightingSlot, 1, resources.lighting.GetAddressOf());
    }
    context->PSSetShaderResources(mapSlot, 1, resources.map.GetAddressOf());
    context->PSSetSamplers(samplerSlot, 1, resources.sampler.GetAddressOf());
}

ID3D11SamplerState* RuralShadow::sampler()
{
    return resources.sampler.Get();
}

void RuralShadow::unbind()
{
    auto* context = Renderer::GetDeviceContext();
    ID3D11Buffer* buffer = nullptr;
    ID3D11ShaderResourceView* map = nullptr;
    ID3D11SamplerState* sampler = nullptr;
    context->PSSetConstantBuffers(lightingSlot, 1, &buffer);
    context->PSSetShaderResources(mapSlot, 1, &map);
    context->PSSetSamplers(samplerSlot, 1, &sampler);
}

void RuralShadow::reset()
{
    resources = {};
    initializationAttempted = false;
}

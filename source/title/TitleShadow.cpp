// =========================================================
// ファイルの情報[TitleShadow.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "title/TitleShadow.h"
#include "title/TitleTrain.h"
#include "heroine/Heroine.h"
#include "gameplay/Camera.h"
#include "editor/graphicsLab/LabLightSettings.h"
#include <DirectXCollision.h>
#include <cstring>
#include <cfloat>
#include <cmath>

using Microsoft::WRL::ComPtr;

namespace
{
    // ビューポート・描画先・主要な描画状態を、通常の描画へ必ず戻す。
    class ShadowPassState
    {
    public:
        explicit ShadowPassState(ID3D11DeviceContext* context) : context(context)
        {
            context->OMGetRenderTargets(1, target.GetAddressOf(), depthTarget.GetAddressOf());
            context->OMGetDepthStencilState(depthState.GetAddressOf(), &stencil);
            context->RSGetState(rasterizer.GetAddressOf());
            context->RSGetViewports(&viewportCount, &viewport);
            context->VSGetShader(vertexShader.GetAddressOf(), nullptr, nullptr);
            context->PSGetShader(pixelShader.GetAddressOf(), nullptr, nullptr);
            context->IAGetInputLayout(layout.GetAddressOf());
        }
        ~ShadowPassState()
        {
            context->OMSetRenderTargets(1, target.GetAddressOf(), depthTarget.Get());
            context->OMSetDepthStencilState(depthState.Get(), stencil);
            context->RSSetState(rasterizer.Get());
            context->RSSetViewports(viewportCount, &viewport);
            context->VSSetShader(vertexShader.Get(), nullptr, 0);
            context->PSSetShader(pixelShader.Get(), nullptr, 0);
            context->IASetInputLayout(layout.Get());
        }
    private:
        ID3D11DeviceContext* context;
        ComPtr<ID3D11RenderTargetView> target;
        ComPtr<ID3D11DepthStencilView> depthTarget;
        ComPtr<ID3D11DepthStencilState> depthState;
        ComPtr<ID3D11RasterizerState> rasterizer;
        ComPtr<ID3D11VertexShader> vertexShader;
        ComPtr<ID3D11PixelShader> pixelShader;
        ComPtr<ID3D11InputLayout> layout;
        D3D11_VIEWPORT viewport{};
        UINT viewportCount = 1, stencil = 0;
    };

    XMMATRIX makeLightProjection(const XMFLOAT3& trainExtents, const Vector3& heroinePosition,
        FXMMATRIX trainWorld, CXMMATRIX view, int resolution)
    {
        XMFLOAT3 corners[BoundingBox::CORNER_COUNT];
        XMVECTOR low = XMVectorReplicate(FLT_MAX), high = XMVectorReplicate(-FLT_MAX);
        const auto include = [&](FXMVECTOR projected)
        {
            low = XMVectorMin(low, projected);
            high = XMVectorMax(high, projected);
        };
        const BoundingBox localTrain({ 0,0,0 }, trainExtents);
        localTrain.GetCorners(corners);
        const auto trainToLight = trainWorld * view;
        for (const auto& corner : corners) include(XMVector3TransformCoord(XMLoadFloat3(&corner), trainToLight));
        // 座席の外へヒロインを動かしても影の範囲から外れない余白。
        const BoundingBox character({ heroinePosition.x, heroinePosition.y + 1, heroinePosition.z }, { 2,2,2 });
        character.GetCorners(corners);
        for (const auto& corner : corners) include(XMVector3TransformCoord(XMLoadFloat3(&corner), view));
        const float width = XMVectorGetX(high - low) + 0.65f;
        const float height = XMVectorGetY(high - low) + 0.65f;
        const float texelX = width / resolution, texelY = height / resolution;
        const float centerX = std::round((XMVectorGetX(low) + XMVectorGetX(high)) * 0.5f / texelX) * texelX;
        const float centerY = std::round((XMVectorGetY(low) + XMVectorGetY(high)) * 0.5f / texelY) * texelY;
        return XMMatrixOrthographicOffCenterLH(centerX - width * 0.5f, centerX + width * 0.5f,
            centerY - height * 0.5f, centerY + height * 0.5f,
            XMVectorGetZ(low) - 1, XMVectorGetZ(high) + 1);
    }
}

// =========================================================
// 静的車体と合成結果の深度マップを解像度変更時だけ作り直す
// =========================================================
bool TitleShadow::initialize(int resolution)
{
    // 作成に失敗した場合も毎フレーム確保し直さず、品質変更時に再試行する。
    if (mapResolution == resolution)
        return shadowMap && sampler && rasterizer && vertexShader && pixelShader && layout;
    shutdown();
    mapResolution = resolution;
    auto* device = Renderer::GetDevice();
    D3D11_TEXTURE2D_DESC texture{};
    texture.Width = texture.Height = resolution;
    texture.MipLevels = texture.ArraySize = texture.SampleDesc.Count = 1;
    texture.Format = DXGI_FORMAT_R32_TYPELESS;
    texture.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    D3D11_DEPTH_STENCIL_VIEW_DESC depth{};
    depth.Format = DXGI_FORMAT_D32_FLOAT;
    depth.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    if (FAILED(device->CreateTexture2D(&texture, nullptr, staticTexture.GetAddressOf()))
        || FAILED(device->CreateDepthStencilView(staticTexture.Get(), &depth, staticDepth.GetAddressOf()))) return false;
    texture.BindFlags |= D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(device->CreateTexture2D(&texture, nullptr, dynamicTexture.GetAddressOf()))
        || FAILED(device->CreateDepthStencilView(dynamicTexture.Get(), &depth, dynamicDepth.GetAddressOf()))) return false;
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_R32_FLOAT;
    view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    view.Texture2D.MipLevels = 1;
    if (FAILED(device->CreateShaderResourceView(dynamicTexture.Get(), &view, shadowMap.GetAddressOf()))) return false;
    D3D11_SAMPLER_DESC comparison{};
    comparison.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    comparison.AddressU = comparison.AddressV = comparison.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
    for (float& channel : comparison.BorderColor) channel = 1;
    comparison.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
    comparison.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(device->CreateSamplerState(&comparison, sampler.GetAddressOf()))) return false;
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    raster.DepthBias = 28;
    raster.SlopeScaledDepthBias = 0.80f;
    raster.DepthBiasClamp = 0.00027f;
    if (FAILED(device->CreateRasterizerState(&raster, rasterizer.GetAddressOf()))) return false;
    Renderer::CreateVertexShader(vertexShader.GetAddressOf(), layout.GetAddressOf(), "shader/TitleShadowVS.cso");
    Renderer::CreatePixelShader(pixelShader.GetAddressOf(), "shader/RuralShadowPS.cso");
    if (!vertexShader || !pixelShader || !layout) return false;
    return true;
}

// =========================================================
// 車体をキャッシュし、GPU上の現在の座り姿勢を追加。再スキニングは不要
// =========================================================
bool TitleShadow::draw(TitleTrain& train, Heroine& heroine, Camera& camera, const XMFLOAT4& sun,
    LabLightingFrame* frame, const TitleShadowSettings& settings)
{
    active = false;
    if (frame) frame->shadow = {};
    if (!frame || !settings.enabled || !settings.valid() || !train.ready() || sun.y <= 0.005f
        || sun.w <= 0.01f || !initialize(settings.resolution)) return false;
    const auto trainWorld = train.GetMatrx();
    const auto center = trainWorld.r[3];
    const auto direction = XMVector3Normalize(XMLoadFloat4(&sun));
    const auto up = fabsf(sun.y) > 0.98f ? XMVectorSet(0,0,1,0) : XMVectorSet(0,1,0,0);
    const auto lightView = XMMatrixLookAtLH(center + direction * 40, center, up);
    const auto lightProjection = makeLightProjection(train.modelHalfExtents(), heroine.GetPosition(), trainWorld,
        lightView, mapResolution);
    const auto viewProjection = lightView * lightProjection;
    XMFLOAT4X4 trainMatrix, lightMatrix;
    XMStoreFloat4x4(&trainMatrix, trainWorld);
    XMStoreFloat4x4(&lightMatrix, viewProjection);
    const bool rebuild = !cacheValid || std::memcmp(&trainMatrix, &cachedTrain, sizeof(trainMatrix)) != 0
        || std::memcmp(&lightMatrix, &cachedViewProjection, sizeof(lightMatrix)) != 0;
    auto* context = Renderer::GetDeviceContext();
    ID3D11ShaderResourceView* noMap = nullptr;
    context->PSSetShaderResources(10, 1, &noMap);
    {
        ShadowPassState previous(context);
        const D3D11_VIEWPORT viewport{ 0,0,float(mapResolution),float(mapResolution),0,1 };
        context->RSSetViewports(1, &viewport);
        context->RSSetState(rasterizer.Get());
        Renderer::SetDepthEnable(true);
        Renderer::SetViewMatrix(lightView);
        Renderer::SetProjectionMatrix(lightProjection);
        context->VSSetShader(vertexShader.Get(), nullptr, 0);
        context->PSSetShader(pixelShader.Get(), nullptr, 0);
        context->IASetInputLayout(layout.Get());
        if (rebuild)
        {
            context->OMSetRenderTargets(0, nullptr, staticDepth.Get());
            context->ClearDepthStencilView(staticDepth.Get(), D3D11_CLEAR_DEPTH, 1, 0);
            train.drawShadow();
            cachedTrain = trainMatrix;
            cachedViewProjection = lightMatrix;
            cacheValid = true;
            ++staticUpdates;
        }
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->CopyResource(dynamicTexture.Get(), staticTexture.Get());
        context->OMSetRenderTargets(0, nullptr, dynamicDepth.Get());
        heroine.drawShadow();
    }
    Renderer::SetViewMatrix(camera.GetViewMatrix());
    Renderer::SetProjectionMatrix(camera.projectionMatrix());
    frame->shadow = { settings.strength, settings.softness / mapResolution, settings.bias };
    XMStoreFloat4x4(&frame->sunViewProjection, XMMatrixTranspose(viewProjection));
    context->PSSetShaderResources(10, 1, shadowMap.GetAddressOf());
    context->PSSetSamplers(7, 1, sampler.GetAddressOf());
    active = true;
    return true;
}

void TitleShadow::shutdown()
{
    staticTexture.Reset(); dynamicTexture.Reset(); staticDepth.Reset(); dynamicDepth.Reset();
    shadowMap.Reset(); sampler.Reset(); rasterizer.Reset(); vertexShader.Reset(); layout.Reset(); pixelShader.Reset();
    mapResolution = 0;
    cacheValid = active = false;
    staticUpdates = 0;
}

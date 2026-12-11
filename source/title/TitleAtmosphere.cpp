// =========================================================
// ファイルの情報[TitleAtmosphere.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "title/TitleAtmosphere.h"
#include "title/TitleAtmosphereFrame.h"
#include "title/TitleAtmosphereState.h"
#include "title/TitleShadow.h"
#include "title/TitleTrain.h"
#include "gameplay/Camera.h"
#include <cmath>

void TitleAtmosphere::update(float seconds, const TitleAtmosphereSettings& settings)
{
    if (!settings.valid() || settings.paused || !std::isfinite(seconds) || seconds <= 0) return;
    // 粒子の各周期は4096秒を割り切るため、長時間再生の折り返しも連続。
    elapsed = std::fmod(elapsed + std::min(seconds,0.1f) * static_cast<double>(settings.dustSpeed), 4096.0);
}

void TitleAtmosphere::setLighting(const LabLightingFrame& frame)
{
    sunDirection = frame.sunDirection;
    sunColor = frame.sunColor;
    lightViewProjection = frame.sunViewProjection;
    shadowBias = frame.shadow.z;
}

// =========================================================
// HDR合成の直前に描く。人物・窓枠の深度を使い、壁越しの光や粒子を防ぐ
// =========================================================
void TitleAtmosphere::draw(Camera& camera, TitleTrain& train, const TitleShadow& shadow,
    const TitleAtmosphereSettings& settings)
{
    if (!settings.valid() || !train.ready() || !Renderer::sceneDepth()) return;
    const bool dust = settings.dustEnabled && settings.dustCount > 0 && settings.dustBrightness > 0;
    const bool shafts = settings.shaftsEnabled && settings.shaftStrength > 0 && shadow.ready();
    if ((!dust && !shafts) || !initialize()) return;
    const int divisor = settings.highQuality ? 2 : 4;
    const bool drawShafts = shafts && resizeShafts(divisor);
    const auto viewProjection = camera.GetViewMatrix() * camera.projectionMatrix();
    const auto trainWorld = train.GetMatrx();
    const auto half = train.modelHalfExtents();
    TitleAtmosphereFrame frame{};
    XMStoreFloat4x4(&frame.inverseViewProjection, XMMatrixTranspose(XMMatrixInverse(nullptr, viewProjection)));
    XMStoreFloat4x4(&frame.viewProjection, XMMatrixTranspose(viewProjection));
    XMStoreFloat4x4(&frame.worldToTrain, XMMatrixTranspose(XMMatrixInverse(nullptr, trainWorld)));
    XMStoreFloat4x4(&frame.trainToWorld, XMMatrixTranspose(trainWorld));
    frame.lightViewProjection = lightViewProjection;
    const auto eye = camera.renderPosition();
    frame.eyeTime = { eye.x,eye.y,eye.z,static_cast<float>(elapsed) };
    // 外板の内側に空気を限定し、床下・天井の外へ粒子を出さない。
    frame.volumeCenter = { 0,half.y*0.1f,0,0 };
    frame.volumeHalfExtents = { half.x*0.90f,half.y*0.84f,half.z*0.96f,0 };
    frame.sunDirection = { sunDirection.x,sunDirection.y,sunDirection.z,shadow.ready() ? 1.0f : 0.0f };
    frame.sunColor = sunColor;
    frame.shafts = { settings.shaftStrength,settings.airDensity,settings.forwardScattering,settings.highQuality ? 48.0f : 32.0f };
    frame.dust = { settings.dustSize,settings.dustBrightness,0,settings.dustSoftness };
    const auto projection = camera.projectionMatrix();
    frame.screen = { float(renderWidth()),float(renderHeight()),XMVectorGetZ(projection.r[2]),XMVectorGetZ(projection.r[3]) };
    frame.sampling = { float((renderWidth()+divisor-1)/divisor),float((renderHeight()+divisor-1)/divisor),
        settings.maxDistance,settings.shaftSharpness };
    frame.particleStyle = { settings.nearBlur,0,shadowBias,XMVectorGetY(projection.r[1]) };

    auto* context = Renderer::GetDeviceContext();
    TitleAtmosphereState previous(context);
    context->OMSetRenderTargets(0, nullptr, nullptr);
    context->OMSetDepthStencilState(noDepth.Get(), 0);
    context->RSSetState(rasterizer.Get());
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->UpdateSubresource(constants.Get(), 0, nullptr, &frame, 0, 0);
    context->VSSetConstantBuffers(13, 1, constants.GetAddressOf());
    context->PSSetConstantBuffers(13, 1, constants.GetAddressOf());
    auto* depth = Renderer::sceneDepth();
    auto* shadowMap = shadow.texture();
    auto* comparison = shadow.comparisonSampler();
    context->PSSetShaderResources(15, 1, &depth);
    context->PSSetShaderResources(10, 1, &shadowMap);
    context->PSSetSamplers(7, 1, &comparison);
    context->VSSetShader(screenVertex.Get(), nullptr, 0);
    if (drawShafts)
    {
        const D3D11_VIEWPORT reduced{ 0,0,frame.sampling.x,frame.sampling.y,0,1 };
        context->RSSetViewports(1, &reduced);
        context->OMSetBlendState(nullptr, nullptr, 0xffffffff);
        context->OMSetRenderTargets(1, shaftsTarget.GetAddressOf(), nullptr);
        context->PSSetShader(shaftsPixel.Get(), nullptr, 0);
        context->Draw(3, 0);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->PSSetShaderResources(16, 1, shaftsTexture.GetAddressOf());
    }
    const D3D11_VIEWPORT full{ 0,0,float(renderWidth()),float(renderHeight()),0,1 };
    context->RSSetViewports(1, &full);
    auto* target = previous.renderTarget();
    context->OMSetRenderTargets(1, &target, nullptr);
    context->OMSetBlendState(additiveBlend.Get(), nullptr, 0xffffffff);
    if (drawShafts)
    {
        context->PSSetShader(composePixel.Get(), nullptr, 0);
        context->Draw(3, 0);
    }
    if (dust)
    {
        context->VSSetShader(dustVertex.Get(), nullptr, 0);
        context->PSSetShader(dustPixel.Get(), nullptr, 0);
        context->Draw(static_cast<UINT>(settings.dustCount)*6, 0);
    }
}

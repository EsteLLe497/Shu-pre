#include "framework/main.h"
#include "graphics/renderer.h"
#include "graphics/animation/animationModel.h"
#include "editor/preview/PoseGhost.h"
#include <d3dcompiler.h>

using Microsoft::WRL::ComPtr;

bool PoseGhost::init()
{
    attempted = true;
    constexpr char source[] = "float4 main():SV_Target { return float4(1.0,0.52,0.16,1); }";
    ComPtr<ID3DBlob> code;
    if (FAILED(D3DCompile(source, sizeof(source)-1, nullptr, nullptr, nullptr, "main", "ps_5_0",
        0, 0, &code, nullptr))) return false;
    auto* device = Renderer::GetDevice();
    D3D11_BLEND_DESC state{};
    auto& color = state.RenderTarget[0];
    color.BlendEnable = TRUE;
    color.SrcBlend = D3D11_BLEND_BLEND_FACTOR;
    color.DestBlend = D3D11_BLEND_INV_BLEND_FACTOR;
    color.BlendOp = color.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    color.SrcBlendAlpha = D3D11_BLEND_ZERO;
    color.DestBlendAlpha = D3D11_BLEND_ONE;
    color.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    D3D11_DEPTH_STENCIL_DESC test{};
    test.DepthEnable = TRUE;
    test.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    test.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    return SUCCEEDED(device->CreateBlendState(&state, &blend)) &&
        SUCCEEDED(device->CreateDepthStencilState(&test, &depth)) &&
        SUCCEEDED(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &pixel));
}

bool PoseGhost::draw(AnimationModel& model, float opacity)
{
    if (!pixel && (attempted || !init())) return false;
    auto* context = Renderer::GetDeviceContext();
    ComPtr<ID3D11PixelShader> oldShader;
    ComPtr<ID3D11BlendState> oldBlend;
    ComPtr<ID3D11DepthStencilState> oldDepth;
    float factors[4]{};
    UINT mask, stencil;
    context->PSGetShader(&oldShader, nullptr, nullptr);
    context->OMGetBlendState(&oldBlend, factors, &mask);
    context->OMGetDepthStencilState(&oldDepth, &stencil);

    const float amount[] = {opacity, opacity, opacity, opacity};
    context->PSSetShader(pixel.Get(), nullptr, 0);
    context->OMSetBlendState(blend.Get(), amount, 0xffffffff);
    context->OMSetDepthStencilState(depth.Get(), 0);
    model.drawOutline(); // Opaque geometry only, with the surface vertex shader.
    context->OMSetDepthStencilState(oldDepth.Get(), stencil);
    context->OMSetBlendState(oldBlend.Get(), factors, mask);
    context->PSSetShader(oldShader.Get(), nullptr, 0);
    return true;
}

// =========================================================
// ファイルの情報[TitleAtmosphereState.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include <d3d11.h>
#include <wrl/client.h>

// 深度をSRVとして読む間だけDSVを外し、後処理へ元の状態を引き渡す。
class TitleAtmosphereState
{
public:
    explicit TitleAtmosphereState(ID3D11DeviceContext* context) : context(context)
    {
        context->OMGetRenderTargets(1, target.GetAddressOf(), depthTarget.GetAddressOf());
        context->OMGetBlendState(blend.GetAddressOf(), blendFactor, &sampleMask);
        context->OMGetDepthStencilState(depth.GetAddressOf(), &stencil);
        context->RSGetState(rasterizer.GetAddressOf());
        context->RSGetViewports(&viewportCount, &viewport);
        context->VSGetShader(vertex.GetAddressOf(), nullptr, nullptr);
        context->PSGetShader(pixel.GetAddressOf(), nullptr, nullptr);
        context->IAGetInputLayout(layout.GetAddressOf());
        context->IAGetPrimitiveTopology(&topology);
        context->VSGetConstantBuffers(13, 1, vertexConstants.GetAddressOf());
        context->PSGetConstantBuffers(13, 1, pixelConstants.GetAddressOf());
        context->PSGetShaderResources(15, 1, sceneDepth.GetAddressOf());
        context->PSGetShaderResources(16, 1, shafts.GetAddressOf());
        context->PSGetShaderResources(10, 1, shadow.GetAddressOf());
        context->PSGetSamplers(7, 1, shadowSampler.GetAddressOf());
    }
    ~TitleAtmosphereState()
    {
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->PSSetShaderResources(15, 1, sceneDepth.GetAddressOf());
        context->PSSetShaderResources(16, 1, shafts.GetAddressOf());
        context->PSSetShaderResources(10, 1, shadow.GetAddressOf());
        context->PSSetSamplers(7, 1, shadowSampler.GetAddressOf());
        context->OMSetRenderTargets(1, target.GetAddressOf(), depthTarget.Get());
        context->OMSetBlendState(blend.Get(), blendFactor, sampleMask);
        context->OMSetDepthStencilState(depth.Get(), stencil);
        context->RSSetState(rasterizer.Get());
        context->RSSetViewports(viewportCount, &viewport);
        context->VSSetShader(vertex.Get(), nullptr, 0);
        context->PSSetShader(pixel.Get(), nullptr, 0);
        context->IASetInputLayout(layout.Get());
        context->IASetPrimitiveTopology(topology);
        context->VSSetConstantBuffers(13, 1, vertexConstants.GetAddressOf());
        context->PSSetConstantBuffers(13, 1, pixelConstants.GetAddressOf());
    }
    ID3D11RenderTargetView* renderTarget() const { return target.Get(); }

private:
    ID3D11DeviceContext* context;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depthTarget;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertex;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixel;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> layout;
    Microsoft::WRL::ComPtr<ID3D11Buffer> vertexConstants, pixelConstants;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> sceneDepth, shafts, shadow;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> shadowSampler;
    D3D11_VIEWPORT viewport{};
    D3D11_PRIMITIVE_TOPOLOGY topology{};
    float blendFactor[4]{};
    UINT sampleMask = 0, stencil = 0, viewportCount = 1;
};

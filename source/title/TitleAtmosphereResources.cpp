// =========================================================
// ファイルの情報[TitleAtmosphereResources.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "title/TitleAtmosphere.h"
#include "title/TitleAtmosphereFrame.h"
#include <d3dcompiler.h>

#pragma comment(lib, "d3dcompiler.lib")

namespace
{
    bool compileAirShader(const wchar_t* path, const char* entry, const char* profile, ID3DBlob** output)
    {
        Microsoft::WRL::ComPtr<ID3DBlob> errors;
        const HRESULT result = D3DCompileFromFile(path, nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
            entry, profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, output, errors.GetAddressOf());
        if (FAILED(result) && errors) OutputDebugStringA(static_cast<const char*>(errors->GetBufferPointer()));
        return SUCCEEDED(result);
    }
}

// =========================================================
// 初回だけ作成。粒子のテクスチャ・頂点バッファ・ソート用配列は不要
// =========================================================
bool TitleAtmosphere::initialize()
{
    if (attempted) return available;
    attempted = true;
    auto* device = Renderer::GetDevice();
    Microsoft::WRL::ComPtr<ID3DBlob> shader;
    const auto vertex = [&](const wchar_t* path, const char* entry, auto& target)
    {
        return compileAirShader(path, entry, "vs_5_0", shader.ReleaseAndGetAddressOf())
            && SUCCEEDED(device->CreateVertexShader(shader->GetBufferPointer(), shader->GetBufferSize(),
                nullptr, target.GetAddressOf()));
    };
    const auto pixel = [&](const wchar_t* path, const char* entry, auto& target)
    {
        return compileAirShader(path, entry, "ps_5_0", shader.ReleaseAndGetAddressOf())
            && SUCCEEDED(device->CreatePixelShader(shader->GetBufferPointer(), shader->GetBufferSize(),
                nullptr, target.GetAddressOf()));
    };
    if (!vertex(L"shader/TitleShafts.hlsl", "airScreenVS", screenVertex)
        || !vertex(L"shader/TitleDust.hlsl", "dustVS", dustVertex)
        || !pixel(L"shader/TitleShafts.hlsl", "shaftsPS", shaftsPixel)
        || !pixel(L"shader/TitleShafts.hlsl", "composeShaftsPS", composePixel)
        || !pixel(L"shader/TitleDust.hlsl", "dustPS", dustPixel)) return false;
    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = sizeof(TitleAtmosphereFrame);
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(device->CreateBuffer(&buffer, nullptr, constants.GetAddressOf()))) return false;
    D3D11_BLEND_DESC blend{};
    auto& output = blend.RenderTarget[0];
    output.BlendEnable = TRUE;
    output.SrcBlend = output.DestBlend = D3D11_BLEND_ONE;
    output.BlendOp = output.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    output.SrcBlendAlpha = D3D11_BLEND_ZERO;
    output.DestBlendAlpha = D3D11_BLEND_ONE;
    output.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN | D3D11_COLOR_WRITE_ENABLE_BLUE;
    if (FAILED(device->CreateBlendState(&blend, additiveBlend.GetAddressOf()))) return false;
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    if (FAILED(device->CreateRasterizerState(&raster, rasterizer.GetAddressOf()))) return false;
    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthEnable = FALSE;
    if (FAILED(device->CreateDepthStencilState(&depth, noDepth.GetAddressOf()))) return false;
    available = true;
    return true;
}

// 標準1/4解像度、高品質1/2解像度。品質を変えたときだけ再確保する。
bool TitleAtmosphere::resizeShafts(int divisor)
{
    if (shaftDivisor == divisor) return shaftsTarget && shaftsTexture;
    shaftDivisor = divisor;
    shaftsTarget.Reset();
    shaftsTexture.Reset();
    D3D11_TEXTURE2D_DESC description{};
    description.Width = (renderWidth()+divisor-1)/divisor;
    description.Height = (renderHeight()+divisor-1)/divisor;
    description.MipLevels = description.ArraySize = description.SampleDesc.Count = 1;
    description.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
    description.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    auto* device = Renderer::GetDevice();
    return SUCCEEDED(device->CreateTexture2D(&description, nullptr, texture.GetAddressOf()))
        && SUCCEEDED(device->CreateRenderTargetView(texture.Get(), nullptr, shaftsTarget.GetAddressOf()))
        && SUCCEEDED(device->CreateShaderResourceView(texture.Get(), nullptr, shaftsTexture.GetAddressOf()));
}

void TitleAtmosphere::shutdown()
{
    constants.Reset(); screenVertex.Reset(); dustVertex.Reset(); shaftsPixel.Reset(); composePixel.Reset(); dustPixel.Reset();
    shaftsTarget.Reset(); shaftsTexture.Reset(); additiveBlend.Reset(); rasterizer.Reset(); noDepth.Reset();
    attempted = available = false;
    shaftDivisor = 0;
    elapsed = 0;
}

#pragma once

#include <d3d11.h>
#include <wrl/client.h>

#include "DirectXTex/DirectXTex.h"

namespace TextureMipmaps
{
    inline bool generateOnGpu(ID3D11Device* device, ID3D11DeviceContext* context,
        const DirectX::ScratchImage& source, DXGI_FORMAT sampleFormat, bool filterSrgb, bool separateAlpha,
        ID3D11ShaderResourceView** output)
    {
        using Microsoft::WRL::ComPtr;
        const auto& metadata = source.GetMetadata();
        if (metadata.dimension != DirectX::TEX_DIMENSION_TEXTURE2D || metadata.arraySize != 1
            || metadata.mipLevels != 1)
            return false;
        const auto& image = *source.GetImage(0, 0, 0);
        const auto powerOfTwo = [](size_t size) { return size && !(size & (size - 1)); };
        // At these sizes the 2x GPU filter matches the CPU box filter.
        if (!powerOfTwo(image.width) || !powerOfTwo(image.height) || (image.width == 1 && image.height == 1))
            return false;
        const auto linearFormat = DirectX::MakeLinear(image.format);
        if (linearFormat != DXGI_FORMAT_R8G8B8A8_UNORM && linearFormat != DXGI_FORMAT_B8G8R8A8_UNORM
            && linearFormat != DXGI_FORMAT_B8G8R8X8_UNORM)
            return false;
        // The CPU path can weight color by alpha unless separate alpha filtering was requested.
        if (!separateAlpha && !source.IsAlphaAllOpaque()) return false;
        const auto filterFormat = filterSrgb ? DirectX::MakeSRGB(image.format) : linearFormat;
        UINT supported{};
        if (FAILED(device->CheckFormatSupport(filterFormat, &supported)) || !(supported & D3D11_FORMAT_SUPPORT_MIP_AUTOGEN))
            return false;

        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = static_cast<UINT>(image.width);
        desc.Height = static_cast<UINT>(image.height);
        desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = filterFormat == sampleFormat ? filterFormat : DirectX::MakeTypeless(image.format);
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
        ComPtr<ID3D11Texture2D> texture;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, texture.GetAddressOf()))) return false;

        D3D11_SHADER_RESOURCE_VIEW_DESC view{};
        view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        view.Texture2D.MipLevels = UINT(-1);
        view.Format = sampleFormat;
        ComPtr<ID3D11ShaderResourceView> samplingView, filteringView;
        if (FAILED(device->CreateShaderResourceView(texture.Get(), &view, samplingView.GetAddressOf()))) return false;
        if (filterFormat != sampleFormat)
        {
            // Filter in linear light through an sRGB view and preserve the material's sampling format.
            view.Format = filterFormat;
            if (FAILED(device->CreateShaderResourceView(texture.Get(), &view, filteringView.GetAddressOf()))) return false;
        }

        context->UpdateSubresource(texture.Get(), 0, nullptr, image.pixels,
            static_cast<UINT>(image.rowPitch), static_cast<UINT>(image.slicePitch));
        context->GenerateMips(filteringView ? filteringView.Get() : samplingView.Get());
        *output = samplingView.Detach();
        return true;
    }
}

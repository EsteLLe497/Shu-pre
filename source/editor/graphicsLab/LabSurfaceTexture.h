// =========================================================
// ファイルの情報[LabSurfaceTexture.h]
//
// 制作者:ozawa souma        日付:2026/11/29
// =========================================================
#pragma once

#include "graphics/TextureMipmaps.h"

namespace LabSurfaceTexture
{
    constexpr float leafAlphaCutoff = 0.43f;

    inline bool load(ID3D11Device* device, const wchar_t* path, bool color,
        ID3D11ShaderResourceView** view, bool alphaCutout = false)
    {
        using namespace DirectX;
        ScratchImage source, mipmaps;
        if (FAILED(LoadFromWICFile(path, WIC_FLAGS_IGNORE_SRGB, nullptr, source))) return false;
        if (!alphaCutout)
        {
            Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
            device->GetImmediateContext(context.GetAddressOf());
            const auto format = source.GetMetadata().format;
            const auto sampleFormat = color ? MakeSRGB(format) : MakeLinear(format);
            if (TextureMipmaps::generateOnGpu(device, context.Get(), source,
                sampleFormat, color, false, view)) return true;
        }
        const auto filter = color ? TEX_FILTER_BOX | TEX_FILTER_SRGB : TEX_FILTER_BOX;
        const bool hasMipmaps = SUCCEEDED(GenerateMipMaps(source.GetImages(), source.GetImageCount(),
            source.GetMetadata(), filter, 0, mipmaps));
        // 葉脈や鋸歯の透過部分は、縮小したときも同じ被覆率を残す。
        if (hasMipmaps && alphaCutout)
            ScaleMipMapsAlphaForCoverage(source.GetImages(), source.GetImageCount(), source.GetMetadata(),
                0, leafAlphaCutoff, mipmaps);
        const auto& image = hasMipmaps ? mipmaps : source;
        const auto encoding = color ? CREATETEX_FORCE_SRGB : CREATETEX_IGNORE_SRGB;
        return SUCCEEDED(CreateShaderResourceViewEx(device, image.GetImages(), image.GetImageCount(),
            image.GetMetadata(), D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE, 0, 0, encoding, view));
    }
}

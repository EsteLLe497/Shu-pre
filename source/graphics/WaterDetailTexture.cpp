#include "framework/main.h"
#include "graphics/WaterDetailTexture.h"
#include <DirectXMath.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <vector>

using DirectX::XMFLOAT4;
using DirectX::XM_2PI;
using Microsoft::WRL::ComPtr;

ComPtr<ID3D11ShaderResourceView> WaterDetailTexture::create(ID3D11Device& device)
{
    constexpr int size = 64, levels = 7, layers = 2;
    std::array<std::vector<BYTE>, layers * levels> pixels;
    std::array<D3D11_SUBRESOURCE_DATA, layers * levels> data{};
    std::mt19937 random(2167);
    const auto pack = [](float value)
    {
        return static_cast<BYTE>(std::max(0.0f, std::min(value, 1.0f)) * 255.0f + 0.5f);
    };
    for (int layer = 0; layer < layers; ++layer)
    {
        // Integer modes create tileable gradients of a periodic height field.
        std::array<XMFLOAT4, 12> waves{};
        for (auto& wave : waves)
        {
            const float x = 1.0f + random() % 7, z = static_cast<int>(random() % 13) - 6.0f;
            wave = { x, z, static_cast<float>(random() % 4096) * (XM_2PI / 4096.0f),
                0.24f / std::hypot(x, z) };
        }
        auto& base = pixels[layer * levels];
        base.resize(size * size * 4);
        for (int z = 0; z < size; ++z)
            for (int x = 0; x < size; ++x)
            {
                float dx = 0.0f, dz = 0.0f, height = 0.0f;
                for (const auto& wave : waves)
                {
                    const float phase = (x * wave.x + z * wave.y) * (XM_2PI / size) + wave.z;
                    const float slope = wave.w * std::cos(phase);
                    dx += wave.x * slope;
                    dz += wave.y * slope;
                    height += std::sin(phase);
                }
                const int offset = (z * size + x) * 4;
                base[offset] = pack(0.5f + 0.34f * dx);
                base[offset + 1] = pack(0.5f + 0.34f * dz);
                base[offset + 2] = pack(0.50f + 0.10f * height);
                base[offset + 3] = 255;
            }
        int side = size;
        for (int level = 0; level < levels; ++level, side /= 2)
        {
            const int subresource = layer * levels + level;
            auto& mip = pixels[subresource];
            if (level > 0)
            {
                const auto& previous = pixels[subresource - 1];
                const int rowStride = side * 8;
                mip.resize(side * side * 4);
                for (int row = 0; row < side; ++row)
                    for (int col = 0; col < side; ++col)
                        for (int c = 0; c < 4; ++c)
                        {
                            const int start = row * rowStride * 2 + col * 8 + c;
                            mip[(row * side + col) * 4 + c] = static_cast<BYTE>((previous[start]
                                + previous[start + 4] + previous[start + rowStride]
                                + previous[start + rowStride + 4] + 2) / 4);
                        }
            }
            data[subresource] = { mip.data(), static_cast<UINT>(side * 4), 0 };
        }
    }
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = size;
    desc.MipLevels = levels;
    desc.ArraySize = layers;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    if (SUCCEEDED(device.CreateTexture2D(&desc, data.data(), &texture)))
        device.CreateShaderResourceView(texture.Get(), nullptr, &view);
    return view;
}

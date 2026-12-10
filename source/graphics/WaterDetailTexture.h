#pragma once
#include <d3d11.h>
#include <wrl/client.h>

namespace WaterDetailTexture
{
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> create(ID3D11Device& device);
}

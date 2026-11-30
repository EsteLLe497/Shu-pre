// =========================================================
// ファイルの情報[RuralShadow.h]
//
// 制作者:ozawa souma        日付:2026/11/29
// =========================================================
#pragma once

#include "Vector3.h"
#include "LabLightSettings.h"
#include <DirectXMath.h>

struct ID3D11SamplerState;

namespace RuralShadow
{
    void draw(const Vector3& eye, const DirectX::XMFLOAT4& sun, DirectX::FXMMATRIX view,
        DirectX::CXMMATRIX projection, const LabLightSettings& settings, LabLightingFrame* frame);
    ID3D11SamplerState* sampler();
    void unbind();
    void reset();
}

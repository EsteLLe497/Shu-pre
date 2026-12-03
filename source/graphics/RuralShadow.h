// =========================================================
// ファイルの情報[RuralShadow.h]
//
// 制作者:ozawa souma        日付:2026/11/29
// =========================================================
#pragma once

#include "framework/Vector3.h"
#include "editor/graphicsLab/LabLightSettings.h"
#include <DirectXMath.h>

struct ID3D11SamplerState;

namespace RuralShadow
{
    bool draw(const Vector3& eye, const DirectX::XMFLOAT4& sun, DirectX::FXMMATRIX view,
        DirectX::CXMMATRIX projection, const LabLightSettings& settings, LabLightingFrame* frame);
    void invalidateShrineBake();
    ID3D11SamplerState* sampler();
    void unbind();
    void reset();
}

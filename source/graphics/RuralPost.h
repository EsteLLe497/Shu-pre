// =========================================================
// ファイルの情報[RuralPost.h]
//
// 制作者:ozawa souma        日付:2026/11/29
// =========================================================
#pragma once

#include "editor/graphicsLab/LabLightSettings.h"

namespace RuralPost
{
    LabLightingFrame* begin(const LabLightSettings& settings, const DirectX::XMFLOAT4& sun,
        float summerSun, float townAtmosphere, float clearSummerSky, bool nightSkyEnabled);
    void bindCamera(DirectX::FXMMATRIX view, DirectX::CXMMATRIX projection, bool fixedShafts = false);
    void compose();
    void reset();
}

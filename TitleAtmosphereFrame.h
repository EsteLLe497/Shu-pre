// =========================================================
// ファイルの情報[TitleAtmosphereFrame.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include <DirectXMath.h>

// shader/TitleAtmosphereCommon.hlsliと同じ16バイト境界で転送する。
struct TitleAtmosphereFrame
{
    DirectX::XMFLOAT4X4 inverseViewProjection, viewProjection, worldToTrain, trainToWorld, lightViewProjection;
    DirectX::XMFLOAT4 eyeTime, volumeCenter, volumeHalfExtents, sunDirection, sunColor;
    DirectX::XMFLOAT4 shafts, dust, screen, sampling, particleStyle;
};
static_assert(sizeof(TitleAtmosphereFrame) == 480);

#ifndef TITLE_CABIN_LIGHTING_HLSLI
#define TITLE_CABIN_LIGHTING_HLSLI

#include "SkyFrame.hlsli"

cbuffer CabinSurface : register(b8)
{
    matrix WorldToCabin;
    float4 CabinScaleAndCoastalLight;
    float4 CabinHalfExtents; // xyz: 車内の半寸法、w: 窓の光の強さ
};

float windowGap(float along)
{
    // train_inside.fbx の側窓の中心と半幅。車内中央では隣の窓からの光も届く。
    static const float2 openings[] = {
        float2(-7.46, 0.51), float2(-6.18, 0.52), float2(-4.10, 0.29), float2(-3.05, 0.29),
        float2(-1.08, 0.53), float2(0.20, 0.55), float2(1.45, 0.55), float2(3.40, 0.29),
        float2(4.45, 0.29), float2(6.52, 0.55)
    };
    float gap = 20.0;
    [unroll]
    for (int i = 0; i < 10; ++i)
    {
        const float2 opening = openings[i];
        gap = min(gap, abs(along - opening.x) - opening.y);
    }
    return gap;
}

float3 coastalIrradiance(float3 position, float3 normal, float height, float underSeat)
{
    const float halfWidth = max(0.1, CabinHalfExtents.x);
    const float halfLength = max(0.1, CabinHalfExtents.z);
    const float skyHeight = CabinHalfExtents.y * 0.28;
    const float seaHeight = -CabinHalfExtents.y * 0.12;
    const float along = position.z * (8.63 / halfLength);
    const float distanceRight = max(0.14, halfWidth - position.x);
    const float distanceLeft = max(0.14, halfWidth + position.x);
    const float gap = windowGap(along);
    const float spreadRight = 1.0 - smoothstep(-0.12, 0.22 + 0.31 * distanceRight, gap);
    const float spreadLeft = 1.0 - smoothstep(-0.12, 0.22 + 0.31 * distanceLeft, gap);
    const float lightRight = spreadRight / (1.0 + distanceRight * 0.45);
    const float lightLeft = spreadLeft / (1.0 + distanceLeft * 0.45);
    const float rightFacing = saturate(0.18 + dot(normal, normalize(float3(distanceRight, skyHeight - position.y, 0))));
    const float leftFacing = saturate(0.18 + dot(normal, normalize(float3(-distanceLeft, skyHeight - position.y, 0))));
    const float aisle = 1.0 - smoothstep(0.35, 0.78, abs(position.x) / halfWidth);
    const float skyOpening = max(smoothstep(0.04, 0.40, height), 0.48 * aisle * saturate(normal.y));
    const float sky = (rightFacing * lightRight + leftFacing * lightLeft) * skyOpening;
    const float towardSea = saturate(dot(normal, normalize(float3(distanceRight, seaHeight - position.y, 0))));
    const float seaTime = smoothstep(-0.085, 0.07, SkySun.y);
    const float ripple = 0.94 + 0.06 * sin(position.y * 4.2 + position.z * 2.1 + SkyCycle.z * 1.6);
    const float sea = towardSea * lightRight * seaTime * ripple;
    // 照らされた床と反対側の壁からの戻り。座席の下は遮蔽で弱める。
    const float returnLight = (0.18 + 0.32 * saturate(-normal.x) + 0.17 * saturate(-normal.y))
        * (0.42 + 0.58 * spreadLeft) * seaTime;
    return (float3(0.56, 0.75, 1.0) * sky * (0.44 + 0.56 * seaTime) * 0.79
        + float3(1.0, 0.57, 0.30) * (sea * 0.95 + returnLight * 1.28)) * underSeat;
}

#endif

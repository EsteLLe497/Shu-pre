#include "common.hlsl"
#include "SkyFrame.hlsli"
#include "SummerClouds.hlsli"

void main(uint vertexId : SV_VertexID, out float4 position : SV_POSITION, out float3 ray : TEXCOORD0,
    nointerpolation out float sunTransmission : TEXCOORD1, nointerpolation out float3 sunRight : TEXCOORD2)
{
    float2 corner = float2((vertexId << 1) & 2, vertexId & 2);
    float2 clip = corner * float2(2.0, -2.0) + float2(-1.0, 1.0);
    position = float4(clip, 1.0, 1.0);
    float3 viewRay = float3(clip / float2(Projection[0][0], Projection[1][1]), 1.0);
    ray = mul((float3x3)View, viewRay);
    // 太陽を覆う雲は全画素で共通。頂点側で中心の透過率を調べ、光条が雲を突き抜けないようにする。
    sunTransmission = 0.0;
    const float3 viewSun = mul(SkySun.xyz, (float3x3)View);
    if (SkySummerLighting.z > 0.0 && viewSun.z > 0.0 && visibleSolarFeatures() > 0.0)
    {
        const float fairWeather = fairCumulusWeight();
        float cloudOpacity = 0.0;
        if (fairWeather > 0.001)
            cloudOpacity += fairWeatherCumulus(SkySun.xyz, CameraPosition.xyz, true).a * fairWeather;
        if (fairWeather < 0.999)
            cloudOpacity += summerClouds(SkySun.xyz, CameraPosition.xyz, true).a * (1.0 - fairWeather);
        sunTransmission = saturate(1.0 - cloudOpacity);
    }
    // View は頂点ステージにある。光条の向きもここで作り、画素側へそのまま渡す。
    const float3 cameraUp = mul((float3x3)View, float3(0, 1, 0));
    const float3 tangent = cross(cameraUp, SkySun.xyz);
    sunRight = tangent * rsqrt(max(dot(tangent, tangent), 0.000001));
}

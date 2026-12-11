// =========================================================
// ファイルの情報[TitleAtmosphereCommon.hlsli]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
cbuffer TitleAir : register(b13)
{
    float4x4 airInverseViewProjection, airViewProjection, airWorldToTrain, airTrainToWorld, airLightViewProjection;
    float4 airEyeTime, airVolumeCenter, airVolumeHalfExtents, airSunDirection, airSunColor;
    float4 airShafts, airDust, airScreen;
    float4 airSampling; // Reduced resolution xy, max distance, edge sharpness.
    float4 airParticleStyle;
};
Texture2D<float> airSceneDepth : register(t15);
Texture2D<float4> airShaftImage : register(t16);
Texture2D<float> airShadow : register(t10);
SamplerComparisonState airShadowSampler : register(s7);

float airViewDepth(float depth)
{
    return abs(airScreen.w / min(depth - airScreen.z, -0.000001));
}

float airVisibility(float3 world)
{
    if (airSunDirection.w < 0.5) return 0;
    float4 light = mul(float4(world, 1), airLightViewProjection);
    float3 ndc = light.xyz / light.w;
    float2 uv = ndc.xy * float2(0.5,-0.5) + 0.5;
    if (any(uv <= 0) || any(uv >= 1) || ndc.z <= 0 || ndc.z >= 1) return 0;
    return airShadow.SampleCmpLevelZero(airShadowSampler, uv, ndc.z - airParticleStyle.z);
}

float airHash(float value)
{
    value = frac(value * 0.1031);
    value *= value + 33.33;
    return frac(value * (value + value));
}

struct AirScreenVertex { float4 position : SV_POSITION; float2 uv : TEXCOORD0; };

AirScreenVertex airScreenVS(uint id : SV_VertexID)
{
    AirScreenVertex output;
    output.uv = float2((id << 1) & 2, id & 2);
    output.position = float4(output.uv * float2(2,-2) + float2(-1,1), 0, 1);
    return output;
}

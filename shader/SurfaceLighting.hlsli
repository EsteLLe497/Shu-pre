// =========================================================
// ファイルの情報[SurfaceLighting.hlsli]
//
// 制作者:ozawa souma        日付:2026/11/29
// =========================================================
#ifndef SURFACE_LIGHTING_HLSLI
#define SURFACE_LIGHTING_HLSLI

static const float SurfacePi = 3.141593;

float3 surfaceF0(float3 albedo, float metallic)
{
    return lerp(0.04.xxx, albedo, metallic);
}

float3 surfaceDirect(float3 albedo, float roughness, float metallic, float3 normal,
    float3 toLight, float3 toEye, float incidence)
{
    // 検証シーンから共用する GGX、Smith、Schlick の直接光。
    const float3 halfway = normalize(toEye + toLight + normal * 0.00001);
    const float facing = max(saturate(dot(normal, toEye)), 0.001);
    const float nh = saturate(dot(normal, halfway));
    const float a2 = pow(max(roughness, 0.08), 4.0);
    const float term = nh * nh * (a2 - 1.0) + 1.0;
    const float distribution = a2 / max(SurfacePi * term * term, 0.00001);
    const float k = (roughness + 1.0) * (roughness + 1.0) / 8.0;
    const float visibility = (incidence / max(incidence * (1.0 - k) + k, 0.001))
        * (facing / (facing * (1.0 - k) + k));
    const float3 f0 = surfaceF0(albedo, metallic);
    const float3 fresnel = f0 + (1.0 - f0) * pow(1.0 - saturate(dot(toEye, halfway)), 5.0);
    const float3 diffuse = (1.0 - fresnel) * (1.0 - metallic) * albedo / SurfacePi;
    return diffuse + distribution * visibility * fresnel / max(4.0 * incidence * facing, 0.001);
}

#endif

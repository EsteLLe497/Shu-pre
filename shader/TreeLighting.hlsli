// =========================================================
// ファイルの情報[TreeLighting.hlsli]
//
// 制作者:ozawa souma        日付:2026/11/29
// =========================================================
#ifndef TREE_LIGHTING_HLSLI
#define TREE_LIGHTING_HLSLI

static const float LabTreeBark = 3.0;
static const float LabTreeFoliage = 4.0;

float3 treeLeafLight(float3 albedo, float3 n, float3 l, float3 v, float shadow, float skyVisibility,
    float thickness, float3 skyLight, float3 sunLight, float transmissionStrength)
{
    // 葉の房の内側は環境光を抑え、逆光では太陽に面した薄い葉を暖かく透かす。
    const float sky = saturate(skyVisibility);
    const float incidence = dot(n, l);
    const float3 ambient = albedo * skyLight * lerp(0.57, 1.11, sky) * lerp(0.80, 1.0, shadow);
    const float wrapped = saturate((incidence + 0.16) / 1.16);
    const float facing = saturate(abs(incidence) * 0.78 + 0.22);
    const float forward = pow(saturate(dot(-l, v) * 0.78 + 0.28), 2.1);
    const float oppositeSides = saturate(-incidence * dot(n, v) * 2.6);
    const float transmission = facing * (forward * 0.66 + oppositeSides * 0.34) * transmissionStrength;
    const float specular = pow(saturate(dot(n, normalize(l + v + n * 0.00001))), 20.0) * wrapped;
    const float3 direct = albedo * wrapped / 3.141593 + 0.010 * specular;
    const float thinness = lerp(0.60, 1.20, 1.0 - thickness);
    const float3 transmitted = albedo * float3(1.62, 1.36, 0.26) * transmission * thinness * lerp(0.06, 0.23, sky);
    return ambient + sunLight * (direct * shadow + transmitted * lerp(shadow, 1.0, 0.10));
}

#endif

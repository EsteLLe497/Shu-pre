// =========================================================
// ファイルの情報[FaceFillLighting.hlsli]
// 制作者:Masatora Tanaka        日付：2026/12/10
// =========================================================
#ifndef FACE_FILL_LIGHTING_HLSLI
#define FACE_FILL_LIGHTING_HLSLI

float3 applyFaceFill(float3 color, float3 base, float3 normal, float3 worldPosition, float lightWeight = 1.0)
{
    float distanceToFace = length(worldPosition - faceFillCenter.xyz);
    float mask = 1.0 - smoothstep(faceFillCenter.w * 0.4, faceFillCenter.w, distanceToFace);
    // 黒い髪・睫毛・瞳孔には明かりを広げず、描き込まれた目元を残す。
    mask *= smoothstep(0.025, 0.16, dot(base, float3(0.2126, 0.7152, 0.0722)));
    float3 view = normalize(CameraPosition.xyz - worldPosition);
    float3 right = normalize(cross(float3(0,1,0), view) + float3(0.0001,0,0));
    float3 toFill = normalize(view + float3(0,0.45,0) + right * 0.28);
    float softLight = saturate(dot(normal, toFill) * 0.65 + 0.35);
    // 空からの淡い反射と車内の暖かな反射を混ぜる。頬の立体感も維持する。
    float3 tint = lerp(float3(0.80,0.90,1.18), float3(1.0,0.78,0.56), faceFillWarmth);
    const float strength = faceFillStrength * lightWeight;
    float3 balanced = color * (1.0 - strength * 0.40)
        + base * tint * (strength * softLight);
    return lerp(color, balanced, mask);
}
#endif

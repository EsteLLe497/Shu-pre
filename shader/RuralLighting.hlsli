// =========================================================
// ファイルの情報[RuralLighting.hlsli]
//
// 制作者:ozawa souma        日付:2026/11/29
// =========================================================
#include "LabLighting.hlsli"
#include "SurfaceLighting.hlsli"
#include "StreetLighting.hlsli"

SamplerComparisonState RuralShadowSampler : register(s7);

float ruralDaylight()
{
    return smoothstep(0.28, 0.86, SkyCycle.x);
}

float3 ruralLabAmbient(float3 normal)
{
    return lerp(srgbToLinear(Light.Ambient.rgb), labAmbient(normal), ruralDaylight());
}

float3 ruralLabSun()
{
    const float blend = SkyWeatherMotion.y > 0.5 ? smoothstep(-0.01, 0.17, SkySun.y) : ruralDaylight();
    return lerp(Light.Diffuse.rgb, SunColor.rgb * SunColor.a, blend);
}

void applyMapFog(inout float3 color, float3 position)
{
    if (!ruralLabLighting())
    {
        applyRuralAir(color, CameraPosition.xyz, position);
        return;
    }
    // Shade the understory between the torii and courtyard, fading at both ends of the path. 担当:ozawa souma  日付:2026/12/01
    if (position.x > 46.0 && position.x < 79.0 && abs(position.z - 10.0) < 15.0)
    {
        const float along = smoothstep(46.0, 54.0, position.x) *
            (1.0 - smoothstep(68.0, 79.0, position.x));
        const float across = 1.0 - smoothstep(7.0, 15.0, abs(position.z - 10.0));
        const float belowCanopy = 1.0 - smoothstep(8.0, 16.0, position.y);
        const float highlight = smoothstep(0.12, 0.42, max(color.r, max(color.g, color.b)));
        const float shade = along * across * belowCanopy * ruralDaylight();
        color *= 1.0 - shade * lerp(0.48, 0.18, highlight);
    }
    const float lighting = ruralDaylight();
    if (lighting >= 0.999)
    {
        color = labFog(color, position);
        return;
    }
    float3 night = linearToSrgb(color);
    applyRuralAir(night, CameraPosition.xyz, position);
    const float3 clear = lerp(srgbToLinear(night), clearLabFog(color, position), lighting);
    color = weatherMapFog(lerp(clear, color, rainMistStrength() * 0.85), position);
}

float ruralSunVisibility(float3 position, float3 normal)
{
    if (ShadowSettings.x <= 0.0 || FogSettings.z > 0.5)
        return 1.0;
    // 斜めに光が当たる壁は自己遮蔽で点が出やすい。面から離し、太陽側へ少し寄せて比較する。
    const float incidence = dot(normal, SkySun.xyz);
    const float3 offsetNormal = incidence >= 0.0 ? normal : -normal;
    [branch]
    if (SkyViewport.w > 0.0)
    {
        position += offsetNormal * lerp(0.006, 0.0025, abs(incidence)) + SkySun.xyz * 0.0015;
        const float2 cabinEdge = abs(mul(float4(position, 1.0), SunViewProjection).xy);
        const float coverage = 1.0 - smoothstep(0.94, 0.997, max(cabinEdge.x, cabinEdge.y));
        const float visibility = sampleSunShadow(LabShadow, RuralShadowSampler, position, normal);
        return lerp(1.0, visibility, coverage);
    }
    position += offsetNormal * lerp(0.036, 0.018, abs(incidence)) + SkySun.xyz * 0.018;
    // 影を描く範囲の端を空や地形に四角く残さない。
    float2 edge = abs(mul(float4(position, 1.0), SunViewProjection).xy);
    float coverage = 1.0 - smoothstep(0.76, 0.97, max(edge.x, edge.y));
    float shadow = sampleSunShadow(LabShadow, RuralShadowSampler, position);
    return lerp(1.0, shadow, coverage);
}

float3 ruralMappedNormal(float3 normal, float3 position, float2 uv, float3 detail)
{
    const float3 dx = ddx(position), dy = ddy(position);
    const float2 uvX = ddx(uv), uvY = ddy(uv);
    const float determinant = uvX.x * uvY.y - uvX.y * uvY.x;
    const float3 alongU = dx * uvY.y - dy * uvX.y;
    const float3 alongV = dy * uvX.x - dx * uvY.x;
    const float3 projected = alongU - normal * dot(normal, alongU);
    if (abs(determinant) <= 1e-12 || dot(projected, projected) < 1e-18)
        return normal;

    // GLB の UV と面の勾配から接空間を作る。UV が左右反転した部品にも対応する。
    const float direction = sign(determinant);
    const float3 tangent = normalize(projected) * direction;
    float3 bitangent = cross(normal, tangent);
    if (dot(bitangent, alongV * direction) < 0.0)
        bitangent = -bitangent;
    return normalize(tangent * detail.x + bitangent * detail.y + normal * detail.z);
}

float3 summerSunlight()
{
    const float3 color = lerp(float3(2.48, 2.32, 2.08), float3(2.55, 2.32, 1.96), SkySummerLighting.y);
    return color * lerp(1.0, 1.35, saturate(SkySummerLighting.x - 1.0));
}

float3 summerSkylight(float3 normal)
{
    const float sky = saturate(normal.y * 0.5 + 0.5);
    const float3 bright = lerp(float3(0.18, 0.19, 0.21), float3(0.31, 0.38, 0.50), sky);
    const float3 shade = lerp(float3(0.049, 0.065, 0.091), float3(0.16, 0.205, 0.26), sky);
    return lerp(bright, shade, SkySummerLighting.y);
}

float3 ruralDisplayColor(float3 linearColor)
{
    if (ruralLabLighting()) return max(linearColor, 0.0);
    // 明部の色比を保ったまま白に近づけ、日なたの白壁や雲と木陰の明暗差を残す。
    const float peak = max(linearColor.r, max(linearColor.g, linearColor.b));
    const float knee = lerp(0.68, 0.62, SkySummerLighting.y);
    const float excess = max(peak - knee, 0.0);
    const float compressed = knee + (1.0 - knee) * excess / (1.0 - knee + excess);
    const float scale = lerp(1.0, min(1.0, compressed / max(peak, knee)), saturate(SkySummerLighting.x));
    float3 color = max(linearColor * scale, 0.0);
    color = lerp(color, dot(color, float3(0.2126, 0.7152, 0.0722)).xxx, 0.19 * SkySummerLighting.y);
    return lerp(color * 12.92, 1.055 * pow(max(color, 0.0), 1.0 / 2.4) - 0.055, step(0.0031308, color));
}

float3 ruralDiffuse(float3 albedo, float3 normal, float visibility, float transmission)
{
    const float direct = saturate(dot(normal, -Light.Direction.xyz));
    const float3 leafTint = float3(1.06, 1.19, 0.53);
    const float3 linearAlbedo = srgbToLinear(saturate(albedo));
    if (ruralLabLighting())
        return linearAlbedo * (ruralLabAmbient(normal)
            + ruralLabSun() * visibility * (direct + leafTint * transmission * GroveLight.y) / SurfacePi);
    const float3 daylight = Light.Ambient.rgb
        + Light.Diffuse.rgb * visibility * (direct + leafTint * transmission);
    const float summer = saturate(SkySummerLighting.x);
    if (summer <= 0.0)
        return albedo * daylight;

    const float3 summerLight = summerSkylight(normal)
        + summerSunlight() * visibility * (direct + leafTint * transmission);
    return lerp(albedo * daylight, ruralDisplayColor(linearAlbedo * summerLight), summer);
}

float3 ruralSurface(float3 linearAlbedo, float roughness, float metallic, float3 normal,
    float3 geometryNormal, float3 toEye, float visibility, float cavity)
{
    const float3 toLight = -Light.Direction.xyz;
    const float incidence = saturate(dot(normal, toLight));
    const float summer = saturate(SkySummerLighting.x);
    // 空の環境光で金属面の暗部を支え、素材の反射は直射光と別に扱う。
    const bool lab = ruralLabLighting();
    const float3 ambient = lab ? ruralLabAmbient(geometryNormal)
        : lerp(srgbToLinear(saturate(Light.Ambient.rgb)), summerSkylight(geometryNormal), summer);
    const float skyFacing = 0.55 + 0.45 * saturate(reflect(-toEye, normal).y * 0.5 + 0.5);
    float3 color = ambient * (linearAlbedo * (1.0 - metallic)
        + surfaceF0(linearAlbedo, metallic) * skyFacing * (0.65 - 0.35 * roughness));
    // 法線マップの凹凸だけが日陰の壁に直射光を拾うのを防ぐ。
    const float litFace = smoothstep(-0.04, 0.14, dot(geometryNormal, toLight));
    const float3 direct = lab ? ruralLabSun() * litFace : lerp(Light.Diffuse.rgb, summerSunlight() * litFace, summer);
    color *= cavity;
    color += surfaceDirect(linearAlbedo, roughness, metallic, normal, toLight, toEye, incidence)
        * direct * ((lab ? 1.0 : SurfacePi) * incidence * visibility);
    return ruralDisplayColor(color);
}

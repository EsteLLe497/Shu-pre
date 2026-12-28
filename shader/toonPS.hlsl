// =========================================================
// ファイルの情報[toonPS.hlsl]
//
// 制作者:Masatora Tanaka        日付：2026/11/11
// =========================================================
#include "common.hlsl"
#include "toonCommon.hlsli"
#include "planetariumLight.hlsli"
// Graphics Lab の人物材質と共通ライティングを追加 担当:ozawa souma        日付:2026/11/28
#include "LabLighting.hlsli"
#include "FaceFillLighting.hlsli"
#include "CharacterLighting.hlsli"
#include "SkyFrame.hlsli"
#include "RuralLighting.hlsli"
#include "TitleCabinLighting.hlsli"

Texture2D baseTexture : register(t0);
SamplerState baseSampler : register(s0);

// 閾値から明部までを段階に分け、それぞれの境界をぼかす。
float getLightBand(float light)
{
    float steps = lightBands - 1;
    float scale = steps / (1.0f - lightThreshold);
    float value = (light - lightThreshold) * scale;
    float boundary = floor(value + 0.5f);
    float softness = clamp(edgeSoftness * scale, 0.0001f, 0.49f);
    float blend = smoothstep(-softness, softness, value - boundary);
    return saturate((boundary + blend) / steps);
}

float4 main(PS_IN pixel) : SV_Target
{
    float4 color = pixel.Diffuse;
    if (Material.TextureEnable)
    {
        float4 texel = baseTexture.Sample(baseSampler, pixel.TexCoord);
        color.a *= texel.a;
        if (useBaseTextures != 0)
            color.rgb *= texel.rgb;
    }

    // 透明な画素が奥の肌や白目を遮らないようにする。
    clip(color.a - Material.AlphaCutoff);
    if (!Material.AlphaBlend)
        color.a = 1.0f;

    color.a *= objectOpacity();

    // Retain cutouts and subtle shape cues without tinting the mask with the fabric or hair.
    if (shadingMode == PartMaskMode)
    {
        float facing = saturate(dot(normalize(pixel.Normal.xyz), normalize(float3(-0.4, 0.8, -0.5))));
        return float4(pixel.Diffuse.rgb * (0.82 + 0.18 * facing), color.a);
    }

    const float3 surfaceColor = color.rgb;
    const bool rural = ruralLabLighting();
    const bool cabin = rural && SkyViewport.w > 0.0 && CabinHalfExtents.x > 0.0;
    const float windowLight = cabin ? saturate(CabinHalfExtents.w) : 1.0;
    const float cabinAmbient = lerp(0.19, 1.0, windowLight);
    if (outlineWidth > 0.0f)
    {
        if (rural)
        {
            float3 outline = srgbToLinear(outlineColor.rgb) * cabinAmbient;
            applyMapFog(outline, pixel.WorldPosition.xyz);
            return float4(outline, color.a);
        }
        return float4(FogSettings.z > 0.5 ? labFog(srgbToLinear(outlineColor.rgb), pixel.WorldPosition.xyz) : outlineColor.rgb, color.a);
    }

    if (FogSettings.z > 0.5 && CharacterMaterialMode > 0.5)
    {
        int profile = (int)Material.Emission.w;
        if (CharacterMaterialMode > 1.5)
            return float4(srgbToLinear(characterMaterialColor(profile)), color.a);
        float3 shaded = shadingMode == 2 ? srgbToLinear(color.rgb)
            : shadeCharacter(color.rgb, normalize(pixel.Normal.xyz), pixel.WorldPosition.xyz, pixel.TexCoord, profile);
        return float4(labFog(shaded, pixel.WorldPosition.xyz), color.a);
    }

    if (shadingMode != 2)
    {
        float3 normal = normalize(pixel.Normal.xyz);
        const float night = cabin ? 0.0 : planetariumLightWeight(pixel.WorldPosition.xyz);
        const float3 albedo = color.rgb;
        const bool labLighting = FogSettings.z > 0.5;
        const float3 toLight = cabin ? SunDirection.xyz : (rural ? -Light.Direction.xyz : (labLighting ? SunDirection.xyz : lightDirection.xyz));
        float incidence = dot(normal, toLight);
        float light = labLighting || rural ? saturate(incidence * 0.76 + 0.24) : saturate(incidence);
        float lightBand = shadingMode == 0 ? getLightBand(light) : light;
        if (labLighting || rural)
        {
            float3 base = srgbToLinear(albedo);
            float3 sky = rural ? ruralLabAmbient(normal) : labAmbient(normal);
            sky = lerp(sky, dot(sky, float3(0.2126, 0.7152, 0.0722)).xxx, 0.4);
            sky *= lerp(shadowTint.rgb * shadowBrightness, 1.0, lightBand);
            // 本編の人物にも共通の太陽と木漏れ日を適用する。担当:ozawa souma        日付:2026/11/29
            const float visibility = rural ? ruralSunVisibility(pixel.WorldPosition.xyz, normal) : labShadow(pixel.WorldPosition.xyz);
            const float3 sun = rural ? ruralLabSun() : SunColor.rgb * SunColor.a;
            float3 direct = sun * (lightBand * visibility / 3.141593);
            if (cabin)
            {
                sky *= cabinAmbient;
                direct *= windowLight * smoothstep(-0.04, 0.20, incidence);
                if (CabinScaleAndCoastalLight.w > 0.0)
                {
                    const float3 position = mul(float4(pixel.WorldPosition.xyz, 1.0), WorldToCabin).xyz
                        * CabinScaleAndCoastalLight.xyz;
                    const float3 localNormal = normalize(mul(float4(normal, 0.0), WorldToCabin).xyz
                        * CabinScaleAndCoastalLight.xyz);
                    const float height = saturate(0.5 + position.y / max(0.1, 2.0 * CabinHalfExtents.y));
                    sky += coastalIrradiance(position, localNormal, height, 1.0)
                        * (0.65 * CabinScaleAndCoastalLight.w);
                }
            }
            color.rgb = base * (sky + direct);
        }
        else
        {
            color.rgb *= lerp(shadowTint.rgb * shadowBrightness, 1.0f, lightBand);
        }

        // 視線に対して浅い角度の面を明るくし、輪郭付近に光を足す。
        if (rimStrength > 0.0f)
        {
            float3 viewDirection = normalize(CameraPosition.xyz - pixel.WorldPosition.xyz);
            float rim = pow(1.0f - saturate(dot(normal, viewDirection)), rimPower);
            color.rgb += (rural ? srgbToLinear(rimColor.rgb) : rimColor.rgb) * (rim * rimStrength * windowLight);
        }
        if (rural)
        {
            color.rgb = lerp(color.rgb, srgbToLinear(albedo * planetariumIrradiance(normal)), night);
            color.rgb += srgbToLinear(saturate(albedo)) * streetIrradiance(pixel.WorldPosition.xyz, normal);
        }
        else if (!labLighting)
            color.rgb = lerp(color.rgb * skySceneTint(), albedo * planetariumIrradiance(normal), night);
    }

    [branch] if (faceFillStrength > 0 && shadingMode != 2 && (FogSettings.z > 0.5 || rural))
        color.rgb = applyFaceFill(color.rgb, srgbToLinear(surfaceColor),
            normalize(pixel.Normal.xyz), pixel.WorldPosition.xyz, windowLight);

    // Keep the cabin's cool skylight and the low sun separate on the character.
    if (cabin && shadingMode != 2)
    {
        const float3 n = normalize(pixel.Normal.xyz);
        const float3 v = normalize(CameraPosition.xyz - pixel.WorldPosition.xyz);
        const float3 base = srgbToLinear(saturate(surfaceColor));
        const float luma = dot(base, float3(0.2126, 0.7152, 0.0722));
        const float edge = 1.0 - saturate(dot(n, v));
        const float skyFacing = saturate(0.5 + 0.5 * n.y);
        const float facing = saturate(0.5 + 0.5 * dot(n, SkySun.xyz));
        const float darkFiber = 1.0 - smoothstep(0.018, 0.125, luma);
        const float crown = smoothstep(0.0, 0.13, pixel.WorldPosition.y - faceFillCenter.y);
        const float glint = saturate(1.0 - abs(n.y - 0.32) * 2.8);
        const float silk = glint * glint * darkFiber * crown;
        const float3 bounce = lerp(float3(0.19, 0.105, 0.065), float3(0.095, 0.17, 0.29), skyFacing);
        color.rgb *= lerp(0.76, 0.96, skyFacing);
        color.rgb += base * bounce * cabinAmbient;
        color.rgb += windowLight * (float3(0.13, 0.092, 0.079) * silk * (0.3 + 0.7 * facing)
            + float3(0.47, 0.206, 0.072) * edge * edge * facing * facing);
    }

    if (FogSettings.z > 0.5)
        return float4(labFog(shadingMode == 2 ? srgbToLinear(color.rgb) : color.rgb, pixel.WorldPosition.xyz), color.a);
    if (rural)
    {
        if (shadingMode == 2) color.rgb = srgbToLinear(color.rgb) * cabinAmbient;
        applyMapFog(color.rgb, pixel.WorldPosition.xyz);
    }
    return float4(color.rgb * exposure, color.a);
}

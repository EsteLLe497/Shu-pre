
#include "common.hlsl"
#include "SkyFrame.hlsli"
#include "SkyColor.hlsli"
#include "RuralLighting.hlsli"
#include "TreeLighting.hlsli"


Texture2D		g_Texture : register(t0);
SamplerState	g_SamplerState : register(s0);
Texture2D RuralNormal : register(t16);
Texture2D RuralMetallicRoughness : register(t17);

float4 shadeLabTree(PS_IN input)
{
    const float3 position = input.WorldPosition.xyz;
    const float3 normal = normalize(input.Normal.xyz);
    const float3 toEye = normalize(CameraPosition.xyz - position);
    float3 color;
    float3 lampAlbedo;
    if (Material.Shininess == LabTreeFoliage)
    {
        const float4 leaf = g_Texture.Sample(g_SamplerState, input.TexCoord);
        // 頂点のアルファは樹冠内での空の見え方。影と色の切り抜きには葉のテクスチャだけを使う。
        clip(leaf.a - Material.AlphaCutoff);
        const float weatherSoftness = ruralLabLighting() ? smoothstep(0.45, 0.95, SkyWeather.x) : 0.0;
        const float shadow = lerp(ruralSunVisibility(position + SkySun.xyz * 0.036, normal), 1.0, weatherSoftness * 0.84);
        const float summer = saturate(SkySummerLighting.x);
        const bool lab = ruralLabLighting();
        const float3 sky = lab ? ruralLabAmbient(normal)
            : lerp(srgbToLinear(saturate(Light.Ambient.rgb)), summerSkylight(normal), summer);
        const float3 sun = lab ? ruralLabSun() : lerp(Light.Diffuse.rgb * 2.3, summerSunlight() * 2.25, summer);
        const float3 albedo = input.Diffuse.rgb * (0.55 + leaf.r * 0.58);
        lampAlbedo = albedo;
        const float3 cloudySky = lab ? ruralLabAmbient(float3(0.0, 0.38, 0.0)) : sky;
        color = ruralDisplayColor(treeLeafLight(albedo, normal, -Light.Direction.xyz, toEye, shadow,
            lerp(input.Diffuse.a, 0.75, weatherSoftness * 0.58), leaf.r,
            lerp(sky, cloudySky, weatherSoftness * 0.70), sun * (1.0 - 0.70 * weatherSoftness),
            SkySun.w * (lab ? GroveLight.y : 1.0) * (1.0 - weatherSoftness * 0.85)));
    }
    else
    {
        // Lab の樹皮は RG が溝の勾配、B がくぼみ、A が粗さ。枝の向きに沿って凹凸を当てる。
        const float2 uv = input.TexCoord * float2(1.0, Material.Emission.x);
        const float3 bark = g_Texture.Sample(g_SamplerState, uv).rgb;
        lampAlbedo = bark;
        const float4 relief = RuralNormal.Sample(g_SamplerState, uv);
        const float2 slope = (relief.rg * 2.0 - 1.0) * Material.Emission.y;
        const float3 detail = float3(slope, sqrt(max(0.001, 1.0 - dot(slope, slope))));
        const float3 mapped = ruralMappedNormal(normal, position, uv, detail);
        const float cavity = lerp(0.48, 1.0, relief.b) * clamp(input.Diffuse.a, 0.58, 1.0);
        const float visibility = ruralSunVisibility(position, normal);
        color = ruralSurface(bark, lerp(relief.a, 0.91, 0.24), 0.0, mapped, normal, toEye, visibility, cavity);
    }
    if (ruralLabLighting()) color += saturate(lampAlbedo) * streetIrradiance(position, normal);
    applyMapFog(color, position);
    return float4(color, objectOpacity());
}

// Negative ambient tags are LandscapeSurface values from AnimationModel.
static const float LandscapeForest = -1.0;
static const float LandscapeMountain = -2.0;
static const float LandscapePlaster = -3.0;
static const float LandscapeTimber = -4.0;
static const float LandscapeStone = -5.0;

float3 weatheredAlbedo(float3 color, float3 position, float3 normal, float surface)
{
    const float2 alongWall = float2(dot(position.xz, float2(0.8, 0.6)), position.y);
    const float2 grainUV = position.xz * 9.0 + position.y * float2(7.1, 10.7);
    const float grainFootprint = length(fwidth(grainUV));
    const float grain = (skyNoise(grainUV) - 0.5) * (1.0 - smoothstep(0.25, 0.75, grainFootprint));
    if (surface == LandscapePlaster)
    {
        const float rain = smoothstep(0.37, 0.78, skyNoise(alongWall * float2(3.8, 0.61)));
        const float3 stain = lerp(1.03.xxx, float3(0.76, 0.79, 0.73), rain * 0.76);
        return color * stain * (1.0 + 0.12 * grain);
    }
    const float patch = skyNoise(position.xz * 1.7 + position.y * float2(0.97, 1.3));
    if (surface == LandscapeTimber)
        return color * lerp(float3(0.82, 0.86, 0.88), float3(1.07, 1.07, 1.04), patch)
            * (1.0 + 0.13 * grain);
    const float damp = smoothstep(0.42, 0.76, patch) * lerp(0.33, 0.70, saturate(normal.y));
    return color * lerp(1.05.xxx, float3(0.63, 0.77, 0.63), damp) * (1.0 + 0.20 * grain);
}

void main(in PS_IN In, out float4 outDiffuse : SV_Target)
{
    [branch]
    if (Material.Shininess == LabTreeBark || Material.Shininess == LabTreeFoliage)
    {
        outDiffuse = shadeLabTree(In);
        return;
    }

	if (Material.TextureEnable)
	{
		outDiffuse = g_Texture.Sample(g_SamplerState, In.TexCoord);
		outDiffuse *= In.Diffuse;
	}
	else
	{
		outDiffuse = In.Diffuse;
	}
    clip(outDiffuse.a - Material.AlphaCutoff);
    // A surviving cutout fragment covers the pixel and writes depth.
    if (!Material.AlphaBlend)
        outDiffuse.a = 1.0f;
    // 直射光にだけ影を掛け、木陰に空からの光を残す。担当:ozawa souma        日付:2026/11/29
    const float3 normal = normalize(In.Normal.xyz);
    [branch]
    if (SkyCloudWind.w > 0.5)
    {
        // Keep the field and valley in blue-green shadow, with warm light on sunward slopes.
        const float3 position = In.WorldPosition.xyz;
        const float distance = length(CameraPosition.xyz - position);
        const float direct = saturate(dot(normal, SkySun.xyz));
        const float3 ambient = lerp(float3(0.115, 0.16, 0.235), float3(0.37, 0.46, 0.63), saturate(normal.y));
        const float3 sun = float3(1.12, 0.47, 0.13) * direct;
        const float3 albedo = srgbToLinear(saturate(outDiffuse.rgb));
        const float facing = saturate(dot(normalize(position - CameraPosition.xyz), SkySun.xyz));
        const float glow = pow(facing, 12.0);
        const float mist = (1.0 - exp2(-0.0036 * max(0.0, distance - 40.0)))
            * exp2(-max(0.0, position.y) * 0.012);
        const float3 air = lerp(float3(0.128, 0.139, 0.21), float3(0.46, 0.19, 0.091), glow);
        const float roots = smoothstep(-0.55, 0.16, position.y);
        const float leaf = saturate((albedo.g - albedo.b) * 4.0) * saturate(-dot(normal, SkySun.xyz));
        const float3 transmitted = float3(0.78, 0.39, 0.085) * leaf * (0.18 + 0.82 * glow);
        outDiffuse.rgb = lerp(albedo * (ambient + sun + transmitted) * (0.64 + 0.36 * roots), air, mist);
        // Break up the distant slopes with broad gullies and smaller tree crowns.
        const float ridge = smoothstep(95.0, 150.0, distance) * smoothstep(1.0, 12.0, position.y);
        const float2 slope = position.zy + position.x * float2(0.71, 0.38);
        const float resolve = 1.0 - smoothstep(0.45, 1.5, length(fwidth(slope)));
        [branch]
        if (ridge > 0.0)
        {
            const float valley = skyNoise(slope * float2(0.045, 0.023));
            const float grove = skyNoise(slope * 0.19 + valley * 2.2);
            const float crowns = (skyNoise(slope * 0.79 + grove) - 0.5) * resolve;
            const float cover = saturate(valley * 0.56 + grove * 0.44 + crowns * 0.36);
            const float3 forest = lerp(float3(0.008, 0.018, 0.027), float3(0.093, 0.112, 0.076), cover);
            const float3 canopy = forest * (0.63 + direct * float3(1.2, 0.64, 0.26));
            outDiffuse.rgb = lerp(outDiffuse.rgb, lerp(canopy, air, mist * 0.77), ridge * 0.86);
        }
        outDiffuse.a *= objectOpacity();
        return;
    }
    const float surface = Material.Ambient.w;
    const bool rural = ruralLabLighting();
    [branch]
    if (rural && (surface == LandscapePlaster || surface == LandscapeTimber || surface == LandscapeStone))
        outDiffuse.rgb = weatheredAlbedo(outDiffuse.rgb, In.WorldPosition.xyz, normal, surface);
    const float damp = rural && (surface == LandscapeTimber || surface == LandscapeStone)
        ? SkyWeatherMotion.z * smoothstep(0.52, 0.95, normal.y) : 0.0;
    outDiffuse.rgb *= 1.0 - 0.30 * damp;

    const float3 toLight = -Light.Direction.xyz;
    const float incidence = dot(normal, toLight);
    const float visibility = ruralSunVisibility(In.WorldPosition.xyz, normal);
    float transmission = 0.0;
    if (!Material.AlphaBlend && Material.Specular.w > 0.0 && SkyCycle.w > 0.0)
    {
        // 検証シーンと同様に、太陽側から葉を透過する光を逆光ほど強くする。
        const float3 toEye = normalize(CameraPosition.xyz - In.WorldPosition.xyz);
        const float forward = pow(saturate(dot(-toLight, toEye)), 4.0);
        transmission = saturate(-incidence) * (0.14 + 0.32 * forward) * SkySun.w;
    }
    float3 color;
    if (rural && (surface == LandscapeForest || surface == LandscapeMountain))
    {
        // The distant forest and the slope use the same palette. A billboard's
        // plane normal does not describe the lighting of the canopy it depicts.
        const bool forest = surface == LandscapeForest;
        const float3 position = In.WorldPosition.xyz;
        const float2 slope = position.xz + position.y * float2(0.43, 0.65);
        const float grove = skyNoise(slope * 0.084);
        const float3 woodland = lerp(float3(0.13, 0.21, 0.14), float3(0.25, 0.33, 0.21), grove);
        const float3 slopeColor = lerp(outDiffuse.rgb * float3(0.82, 0.91, 0.98), woodland, 0.56);
        const float3 crownColor = lerp(outDiffuse.rgb * float3(0.78, 0.87, 0.99), woodland, 0.25);
        const float3 canopyNormal = normalize(float3(normal.x, 1.7, normal.z));
        color = ruralDiffuse(forest ? crownColor : slopeColor, forest ? canopyNormal : normal, visibility, 0.0);
    }
    else if (Material.Shininess >= 1.0)
    {
        float2 roughMetal = Material.Emission.xy;
        if (Material.Shininess >= 2.0)
            roughMetal *= RuralMetallicRoughness.Sample(g_SamplerState, In.TexCoord).gb;
        float3 surfaceNormal = normal;
        if (Material.Emission.z > 0.0)
        {
            float3 detail = RuralNormal.Sample(g_SamplerState, In.TexCoord).xyz * 2.0 - 1.0;
            detail.xy *= Material.Emission.z;
            // 遠くの瓦などで法線が平均化された分だけ粗さを足し、反射のちらつきを抑える。
            roughMetal.x = saturate(sqrt(roughMetal.x * roughMetal.x + max(0.0, 1.0 - length(detail)) * 0.38));
            surfaceNormal = ruralMappedNormal(normal, In.WorldPosition.xyz, In.TexCoord, detail);
        }
        const float3 toEye = normalize(CameraPosition.xyz - In.WorldPosition.xyz);
        color = ruralSurface(srgbToLinear(saturate(outDiffuse.rgb)), lerp(roughMetal.x, 0.34, damp), roughMetal.y,
            surfaceNormal, normal, toEye, visibility, 1.0);
    }
    else
    {
        color = ruralDiffuse(outDiffuse.rgb, normal, visibility, transmission);
    }
    if (rural)
    {
        color += srgbToLinear(saturate(outDiffuse.rgb)) * streetIrradiance(In.WorldPosition.xyz, normal);
        if (damp > 0.01 && StreetLightOptions.y > 0.0)
            color += streetWaterReflection(In.WorldPosition.xyz, normal,
                normalize(CameraPosition.xyz - In.WorldPosition.xyz), 0.44) * damp * 0.27;
        if (Material.Emission.w < -1.5)
            color += StreetLightOptions.y * (float3(0.31, 0.46, 0.57) + srgbToLinear(saturate(outDiffuse.rgb)));
        else if (Material.Emission.w < 0.0)
            color += streetLensEmission(In.WorldPosition.xyz);
    }
    applyMapFog(color, In.WorldPosition.xyz);
    outDiffuse.rgb = color;
    outDiffuse.a *= objectOpacity();
	
}

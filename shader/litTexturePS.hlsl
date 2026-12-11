
#include "common.hlsl"
#include "SkyFrame.hlsli"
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
        const float shadow = ruralSunVisibility(position + SkySun.xyz * 0.036, normal);
        const float summer = saturate(SkySummerLighting.x);
        const bool lab = ruralLabLighting();
        const float3 sky = lab ? ruralLabAmbient(normal)
            : lerp(srgbToLinear(saturate(Light.Ambient.rgb)), summerSkylight(normal), summer);
        const float3 sun = lab ? ruralLabSun() : lerp(Light.Diffuse.rgb * 2.3, summerSunlight() * 2.25, summer);
        const float3 albedo = input.Diffuse.rgb * (0.55 + leaf.r * 0.58);
        lampAlbedo = albedo;
        color = ruralDisplayColor(treeLeafLight(albedo, normal, -Light.Direction.xyz, toEye, shadow,
            input.Diffuse.a, leaf.r, sky, sun, SkySun.w * (lab ? GroveLight.y : 1.0)));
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
        const float3 ambient = lerp(float3(0.25, 0.31, 0.40), float3(0.41, 0.48, 0.55), saturate(normal.y));
        const float3 sun = float3(0.89, 0.43, 0.14) * direct;
        const float3 albedo = srgbToLinear(saturate(outDiffuse.rgb));
        const float mist = 0.42 * smoothstep(70.0, 685.0, distance) * exp2(-max(0.0, position.y) * 0.010);
        outDiffuse.rgb = lerp(albedo * (ambient + sun), float3(0.17, 0.14, 0.132), mist);
        outDiffuse.a *= objectOpacity();
        return;
    }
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
    if (Material.Shininess >= 1.0)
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
        color = ruralSurface(srgbToLinear(saturate(outDiffuse.rgb)), roughMetal.x, roughMetal.y,
            surfaceNormal, normal, toEye, visibility, 1.0);
    }
    else
    {
        color = ruralDiffuse(outDiffuse.rgb, normal, visibility, transmission);
    }
    if (ruralLabLighting())
    {
        color += srgbToLinear(saturate(outDiffuse.rgb)) * streetIrradiance(In.WorldPosition.xyz, normal);
        if (Material.Emission.w < -1.5)
            color += StreetLightOptions.y * (float3(0.31, 0.46, 0.57) + srgbToLinear(saturate(outDiffuse.rgb)));
        else if (Material.Emission.w < 0.0)
            color += streetLensEmission(In.WorldPosition.xyz);
    }
    applyMapFog(color, In.WorldPosition.xyz);
    outDiffuse.rgb = color;
    outDiffuse.a *= objectOpacity();
	
}

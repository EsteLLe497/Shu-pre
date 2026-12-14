
#include "common.hlsl"
#include "planetariumLight.hlsli"
#include "SkyFrame.hlsli"
#include "RuralLighting.hlsli"


Texture2D		g_Texture : register(t0);
Texture2D SoilTexture : register(t1);
Texture2D GrassTexture : register(t2);
Texture2D<float2> TerrainPaint : register(t3);
Texture2D<float2> ShorePaint : register(t6);
Texture2D ShoreGravel : register(t7);
Texture2D<float4> AuthoredRoadMask : register(t8);
SamplerState	g_SamplerState : register(s0);
SamplerState PaintSampler : register(s1);

float terrainVariation(float2 p)
{
    // Interpolated lattice noise for color changes that do not repeat with the detail textures.
    float2 cell = floor(p);
    float2 w = frac(p);
    w = w * w * (3.0 - 2.0 * w);
    float4 n = frac((cell.x + float4(0.0, 1.0, 0.0, 1.0)) * 0.1031
                  + (cell.y + float4(0.0, 0.0, 1.0, 1.0)) * 0.11369);
    n = frac(n * (n + 19.19) * (n + 43.17));
    return lerp(lerp(n.x, n.y, w.x), lerp(n.z, n.w, w.x), w.y);
}

#include "StationRoad.hlsli"

void main(in PS_IN In, out float4 outDiffuse : SV_Target)
{

	if (Material.TextureEnable)
	{
		outDiffuse = g_Texture.Sample(g_SamplerState, In.TexCoord * 20.0);
        float2 weights = TerrainPaint.SampleLevel(PaintSampler, In.TexCoord, 0);
        float total = saturate(weights.x + weights.y);
        float2 detailUV = In.TexCoord * 74.0;
        float2 gradX = ddx(detailUV), gradY = ddy(detailUV);
        [branch]
        if (total > 0.0)
        {
            float3 soil = SoilTexture.SampleGrad(g_SamplerState, detailUV, gradX, gradY).rgb;
            float3 grass = GrassTexture.SampleGrad(g_SamplerState, detailUV, gradX, gradY).rgb;
            float2 ground = In.WorldPosition.xz;
            float broad = terrainVariation(ground * 0.095);
            float patch = terrainVariation(ground * 0.43);
            float variation = broad * 0.64 + patch * 0.36;
            float3 earthTint = lerp(float3(0.72, 0.71, 0.68), float3(1.19, 1.13, 1.04), variation);
            float3 grassTint = lerp(float3(0.69, 0.78, 0.74), float3(1.17, 1.12, 0.94), variation);
            // 強い直射光の下でも草が黄色に寄りすぎないよう、地面の緑の色を整える。
            grassTint *= lerp(1.0.xxx, float3(0.87, 0.95, 1.03), SkySummerLighting.w);

            // Break up the transition while preserving the coverage and fully painted areas.
            float grassShare = weights.y / max(total, 0.0001);
            grassShare += (variation - 0.5) * 1.2 * grassShare * (1.0 - grassShare);
            float3 surface = lerp(soil * earthTint, grass * grassTint, grassShare);
            outDiffuse.rgb = lerp(outDiffuse.rgb, surface, total);
        }
		outDiffuse *= In.Diffuse;
	}
	else
	{
		outDiffuse = In.Diffuse;
	}

    [branch]
    if (fmod(Material.Emission.w, 2.0) > 0.0)
    {
        float2 shore = ShorePaint.SampleLevel(PaintSampler, In.TexCoord, 0);
        [branch]
        if (max(shore.x, shore.y) > 0.0)
        {
            float2 world = In.WorldPosition.xz;
            float2 uv = world * 0.68;
            float3 gravel = ShoreGravel.Sample(g_SamplerState, uv).rgb;
            float3 soil = SoilTexture.Sample(g_SamplerState, uv * 0.84).rgb;
            float incline = 1.0 - saturate(normalize(In.Normal.xyz).y);
            float breakup = terrainVariation(world * 0.9) - 0.5;
            float riverWet = smoothstep(0.52, 0.97, shore.x + breakup * 0.09);
            float rock = smoothstep(0.11, 0.45, incline + breakup * 0.10);
            float3 bank = lerp(gravel * float3(1.10, 1.05, 0.94), soil * 0.60, riverWet * (1.0 - rock));
            outDiffuse.rgb = lerp(outDiffuse.rgb, bank, saturate(shore.x * 1.18));

            float damp = smoothstep(0.66, 1.0, shore.y + breakup * 0.08);
            float grain = dot(lerp(gravel, soil, 0.60), float3(0.30, 0.55, 0.15));
            float3 sand = float3(0.76, 0.66, 0.47) * (0.76 + grain * 0.58 + breakup * 0.13);
            sand *= lerp(1.0.xxx, float3(0.64, 0.66, 0.67), damp);
            outDiffuse.rgb = lerp(outDiffuse.rgb, lerp(sand, gravel * 0.90, rock), saturate(shore.y * 1.2));
        }
    }

    [branch]
    if (Material.Emission.w >= 2.0)
    {
        float3 mask = AuthoredRoadMask.SampleLevel(PaintSampler, In.TexCoord, 0).rgb;
        float blend = max(mask.x, mask.y);
        float2 world = In.WorldPosition.xz;
        float2 uv = world * 0.65;
        float3 soil = SoilTexture.Sample(g_SamplerState, uv).rgb * float3(1.0, 0.89, 0.75);
        float3 gravel = ShoreGravel.Sample(g_SamplerState, uv).rgb * float3(0.92, 0.87, 0.79);
        outDiffuse.rgb = lerp(outDiffuse.rgb, lerp(soil, gravel, mask.y / max(mask.x + mask.y, 0.0001)), blend);

        float2 aggregateUV = world * 1.3;
        float2 gradX = ddx(aggregateUV), gradY = ddy(aggregateUV);
        [branch]
        if (mask.z > 0.0)
        {
            float3 aggregate = ShoreGravel.SampleGrad(g_SamplerState, aggregateUV, gradX, gradY).rgb;
            float grain = dot(aggregate, float3(0.2126, 0.7152, 0.0722));
            float wear = smoothstep(0.39, 0.65, terrainVariation(world * 0.68)
                * 0.68 + terrainVariation(world * 2.3) * 0.32);
            outDiffuse.rgb = lerp(outDiffuse.rgb, asphaltAlbedo(grain, wear), mask.z);
        }
    }

    const float night = planetariumLightWeight(In.WorldPosition.xyz);
    // 地面の木漏れ日は太陽光にだけ掛け、既存の夜間照明と地形ペイントを活かす。担当:ozawa souma        日付:2026/11/29
    const float3 normal = normalize(In.Normal.xyz);
    const float visibility = ruralSunVisibility(In.WorldPosition.xyz, normal);
    float3 dayColor = ruralDiffuse(outDiffuse.rgb, normal, visibility, 0.0);
    float3 asphalt, roadNormal;
    float road;
    stationRoad(In.WorldPosition.xyz, normal, asphalt, roadNormal, road);
    [branch]
    if (road > 0.0)
    {
        const float3 toEye = normalize(CameraPosition.xyz - In.WorldPosition.xyz);
        const float3 roadColor = ruralSurface(srgbToLinear(asphalt), 0.86, 0.0, roadNormal, normal, toEye, visibility, 1.0);
        dayColor = lerp(dayColor, roadColor, road);
        outDiffuse.rgb = lerp(outDiffuse.rgb, asphalt, road);
    }
    const float3 nightColor = outDiffuse.rgb * planetariumIrradiance(normal);
    const bool rural = ruralLabLighting();
    const float3 lampLight = rural ? srgbToLinear(saturate(outDiffuse.rgb)) * streetIrradiance(In.WorldPosition.xyz, normal) : 0.0;
    outDiffuse.rgb = lerp(dayColor, rural ? srgbToLinear(nightColor) : nightColor, night) + lampLight;
    applyMapFog(outDiffuse.rgb, In.WorldPosition.xyz);
	
}

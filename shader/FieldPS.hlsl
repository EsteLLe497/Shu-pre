
#include "common.hlsl"
#include "planetariumLight.hlsli"
#include "SkyFrame.hlsli"
#include "RuralLighting.hlsli"
#include "RainSurface.hlsli"
#include "TerrainRain.hlsli"


Texture2D		g_Texture : register(t0);
Texture2D SoilTexture : register(t1);
Texture2D GrassTexture : register(t2);
Texture2D<float2> TerrainPaint : register(t3);
Texture2D<float2> ShorePaint : register(t6);
Texture2D ShoreGravel : register(t7);
Texture2D<float4> AuthoredRoadMask : register(t8);
SamplerState	g_SamplerState : register(s0);
SamplerState PaintSampler : register(s1);

#include "StationRoad.hlsli"

void main(in PS_IN In, out float4 outDiffuse : SV_Target)
{
    float grassCoverage = 0.74;
    float pavedCoverage = 0.0;

	if (Material.TextureEnable)
	{
		outDiffuse = g_Texture.Sample(g_SamplerState, In.TexCoord * 20.0);
        float2 weights = TerrainPaint.SampleLevel(PaintSampler, In.TexCoord, 0);
        float total = saturate(weights.x + weights.y);
        const float2 ground = In.WorldPosition.xz;
        const float2 dx = ddx(ground), dy = ddy(ground);
        const float footprint = max(length(dx), length(dy));
        const float2 soilUV = In.TexCoord * 74.0;
        const float2 soilX = ddx(soilUV), soilY = ddy(soilUV);
        [branch]
        if (total > 0.0)
        {
            const float broad = terrainVariation(ground * 0.083);
            const float small = terrainVariation(ground * 0.56 + 4.7);
            const float variation = broad * 0.64 + small * 0.36;
            float3 soil = SoilTexture.SampleGrad(g_SamplerState, soilUV, soilX, soilY).rgb
                * lerp(float3(0.66, 0.66, 0.62), float3(1.18, 1.13, 1.05), variation);
            float3 grass = GrassTexture.SampleGrad(g_SamplerState, soilUV, soilX, soilY).rgb
                * lerp(float3(0.69, 0.78, 0.74), float3(1.17, 1.12, 0.94), variation);
            float grassShare = weights.y / max(total, 0.0001);
            float3 surface = lerp(soil, grass, grassShare);
            float paintOpacity = total;

            if (ruralLabLighting())
            {
                // Two rotated scales keep the near blades and break up distant repetition.
                const float2x2 orientation = float2x2(0.71, 0.705, -0.705, 0.71);
                const float2 textureUV = mul(ground, orientation);
                const float2 textureX = mul(dx, orientation), textureY = mul(dy, orientation);
                const float3 flecks = GrassTexture.SampleGrad(g_SamplerState,
                    textureUV * 0.92 + 3.1, textureX * 0.92, textureY * 0.92).rgb;
                const float patch = terrainVariation(ground * 0.41 - 11.0);
                const float green = smoothstep(0.24, 0.83, broad * 0.54 + patch * 0.46);
                const float fine = 1.0 - smoothstep(0.025, 0.17, footprint);
                grass = lerp(grass, flecks, 0.37 * fine);
                const float luma = dot(grass, float3(0.2126, 0.7152, 0.0722));
                const float3 leafColor = lerp(float3(0.98, 0.96, 0.62), float3(0.72, 0.92, 0.54), green);
                grass = lerp(luma.xxx * leafColor, grass, 0.26);
                grass = lerp(leafColor * lerp(0.23, 0.38, variation), grass, 0.49 + 0.51 * fine);
                grass *= lerp(0.79, 1.03, broad);

                const float2 layers = terrainPaintBlend(weights, ground, footprint);
                paintOpacity = layers.x;
                grassShare = layers.y;
                const float bareBetweenBlades = (1.0 - smoothstep(0.20, 0.43, luma))
                    * (1.0 - smoothstep(0.44, 0.84, green)) * 0.22 * fine;
                const float3 earthColor = srgbToLinear(soil);
                const float3 turfColor = lerp(srgbToLinear(grass), earthColor, bareBetweenBlades);
                surface = linearToSrgb(lerp(earthColor, turfColor, grassShare));
            }
            grassCoverage = lerp(grassCoverage, grassShare, paintOpacity);
            outDiffuse.rgb = lerp(outDiffuse.rgb, surface, paintOpacity);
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
            if (ruralLabLighting() && shore.x > 0.0)
            {
                const float sediment = terrainVariation(world * 0.56);
                const float dampness = smoothstep(0.28, 0.90, shore.x + (sediment - 0.5) * 0.30);
                const float3 dry = gravel * float3(0.97, 0.94, 0.87);
                const float3 wet = lerp(soil, gravel, rock * 0.74) * float3(0.59, 0.61, 0.60);
                bank = lerp(dry, wet, dampness) * lerp(0.88, 1.10, sediment);
            }
            outDiffuse.rgb = lerp(outDiffuse.rgb, bank, saturate(shore.x * 1.18));

            float damp = smoothstep(0.66, 1.0, shore.y + breakup * 0.08);
            float grain = dot(lerp(gravel, soil, 0.60), float3(0.30, 0.55, 0.15));
            float3 sand = float3(0.76, 0.66, 0.47) * (0.76 + grain * 0.58 + breakup * 0.13);
            sand *= lerp(1.0.xxx, float3(0.64, 0.66, 0.67), damp);
            outDiffuse.rgb = lerp(outDiffuse.rgb, lerp(sand, gravel * 0.90, rock), saturate(shore.y * 1.2));
            grassCoverage *= 1.0 - max(shore.x, shore.y);
        }
    }

    [branch]
    if (Material.Emission.w >= 2.0)
    {
        float3 mask = AuthoredRoadMask.SampleLevel(PaintSampler, In.TexCoord, 0).rgb;
        float blend = max(mask.x, mask.y);
        pavedCoverage = mask.z;
        grassCoverage *= 1.0 - max(blend, pavedCoverage);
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
    const bool rural = ruralLabLighting();
    const float wetness = rural ? SkyWeatherMotion.z : 0.0;
    float3 asphalt, roadNormal;
    float road;
    stationRoad(In.WorldPosition.xyz, normal, asphalt, roadNormal, road);
    const float pavement = saturate(max(pavedCoverage, road));
    const float3 position = In.WorldPosition.xyz;
    float film = 0.0;
    [branch]
    if (wetness > 0.008)
    {
        const float exposed = 1.0 - grassCoverage * (1.0 - road);
        film = rainFilm(position.xz, exposed, pavement, wetness);
        const float saturation = saturate(wetness * lerp(0.72, 0.94, exposed) + film * 0.26);
        // Water displaces air in the surface pores and deepens the diffuse color.
        // Keep the aggregate visible beneath the separate reflective film.
        outDiffuse.rgb *= lerp(1.0, lerp(0.63, 0.80, grassCoverage), saturation);
        asphalt *= lerp(1.0, 0.64, saturation);
    }
    float3 dayColor = ruralDiffuse(outDiffuse.rgb, normal, visibility, 0.0);
    [branch]
    if (road > 0.0)
    {
        const float3 toEye = normalize(CameraPosition.xyz - In.WorldPosition.xyz);
        const float roughness = lerp(0.86, 0.48, wetness);
        // Fill the fine aggregate relief with water. The separate film supplies
        // the smooth sky reflection instead of tiny glittering stone highlights.
        const float3 wetRoadNormal = normalize(lerp(roadNormal, normal, saturate(film * 0.86)));
        const float3 roadColor = ruralSurface(srgbToLinear(asphalt), roughness, 0.0, wetRoadNormal, normal, toEye, visibility, 1.0);
        dayColor = lerp(dayColor, roadColor, road);
        outDiffuse.rgb = lerp(outDiffuse.rgb, asphalt, road);
    }
    const float3 nightColor = outDiffuse.rgb * planetariumIrradiance(normal);
    const float3 lampLight = rural ? srgbToLinear(saturate(outDiffuse.rgb)) * streetIrradiance(In.WorldPosition.xyz, normal) : 0.0;
    outDiffuse.rgb = lerp(dayColor, rural ? srgbToLinear(nightColor) : nightColor, night) + lampLight;
    applyMapFog(outDiffuse.rgb, In.WorldPosition.xyz);
	
}

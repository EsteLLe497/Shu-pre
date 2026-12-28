#include "common.hlsl"
#include "RuralLighting.hlsli"
#include "RainSurface.hlsli"
#include "TerrainRain.hlsli"
SamplerState g_SamplerState : register(s0);
#include "StationRoad.hlsli"

Texture2D<float2> TerrainPaint : register(t3);
Texture2D<float2> ShorePaint : register(t6);
Texture2D GravelRelief : register(t7);
Texture2D<float4> AuthoredRoadMask : register(t8);
Texture2D<float4> OpaqueColor : register(t11);
Texture2D<float> OpaqueDepth : register(t12);
SamplerState PaintSampler : register(s1);

float3 skyOnGround(float3 direction)
{
    const float2 cloudUV = direction.xz / (0.42 + max(direction.y, 0.0)) * 1.35 - SkyWeatherClouds.xy * 0.0027;
    const float cloud = 0.71 * terrainVariation(cloudUV) + 0.29 * terrainVariation(cloudUV * 2.04 + 6.7);
    const float3 overcast = rainAirLight(direction) * lerp(0.74, 1.23, cloud);
    const float3 clear = float3(0.17, 0.32, 0.55) * SkyCycle.x + float3(0.012, 0.018, 0.026);
    return lerp(clear, overcast, smoothstep(0.27, 0.93, SkyWeather.x));
}

bool groundRayDepth(float3 position, float2 dimensions, out float2 uv, out float depth, out float sceneDepth)
{
    const float4 clip = mul(float4(position, 1.0), LabViewProjection);
    const float3 ndc = clip.xyz / max(clip.w, 0.0001);
    uv = ndc.xy * float2(0.5, -0.5) + 0.5;
    depth = ndc.z;
    sceneDepth = OpaqueDepth.Load(int3(int2(clamp(uv * dimensions, 0.0, dimensions - 1.0)), 0));
    return clip.w > 0.0 && all(uv > 0.0) && all(uv < 1.0) && depth > 0.0 && depth < 1.0;
}

float4 groundReflection(float3 origin, float3 ray)
{
    const float2 dimensions = 1.0 / SkyViewport.xy;
    float previous = 0.13;
    float travel = 0.25;
    bool inFront = false;
    [loop]
    for (int i = 0; i < 15; ++i)
    {
        float2 uv;
        float depth, sceneDepth;
        if (!groundRayDepth(origin + ray * travel, dimensions, uv, depth, sceneDepth)) break;
        if (inFront && depth >= sceneDepth && sceneDepth < 0.99999)
        {
            float lower = previous, upper = travel;
            [unroll]
            for (int j = 0; j < 3; ++j)
            {
                const float mid = (lower + upper) * 0.5;
                groundRayDepth(origin + ray * mid, dimensions, uv, depth, sceneDepth);
                if (depth < sceneDepth) lower = mid;
                else upper = mid;
            }
            const float3 hit = origin + ray * upper;
            groundRayDepth(hit, dimensions, uv, depth, sceneDepth);
            const float4 scene = mul(float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), sceneDepth, 1.0),
                LabInverseViewProjection);
            const float3 visible = scene.xyz / max(scene.w, 0.0001);
            if (sceneDepth < 0.99999 && visible.y > origin.y + 0.035)
            {
                const float2 border = min(uv, 1.0 - uv);
                const float fade = smoothstep(0.009, 0.082, min(border.x, border.y));
                const float margin = 0.18 + upper * 0.024;
                const float confidence = 1.0 - smoothstep(margin, margin * 2.8, length(hit - visible));
                const float weight = confidence * fade * (1.0 - smoothstep(13.0, 23.0, upper));
                if (weight > 0.01) return float4(OpaqueColor.SampleLevel(PaintSampler, uv, 0).rgb, weight);
            }
        }
        inFront = depth < sceneDepth;
        previous = travel;
        travel = travel * 1.29 + 0.03;
    }
    return 0.0;
}

float4 main(PS_IN input) : SV_Target
{
    const float3 position = input.WorldPosition.xyz;
    const float3 dx = ddx(position), dy = ddy(position);
    const float footprint = max(length(dx.xz), length(dy.xz));
    const float uvFootprint = max(length(ddx(input.TexCoord)), length(ddy(input.TexCoord)));
    const float3 eyeOffset = CameraPosition.xyz - position;
    const float distance = length(eyeOffset);
    const float3 toEye = eyeOffset / max(distance, 0.001);
    const float3 normal = normalize(input.Normal.xyz);

    float3 asphalt, roadNormal;
    float road;
    stationRoad(position, normal, asphalt, roadNormal, road);
    const float2 paint = TerrainPaint.SampleLevel(PaintSampler, input.TexCoord, 0);
    const float3 authored = AuthoredRoadMask.SampleLevel(PaintSampler, input.TexCoord, 0).rgb;
    const float2 shore = ShorePaint.SampleLevel(PaintSampler, input.TexCoord, 0);
    const float2 layers = terrainPaintBlend(paint, position.xz, footprint);
    const float grass = lerp(0.74, layers.y, layers.x);
    const float dryLayers = max(max(authored.x, authored.y), max(shore.x, shore.y));
    const float pavement = saturate(max(authored.z, road));
    const float exposed = 1.0 - grass * (1.0 - max(dryLayers, pavement));
    const float film = rainFilm(position.xz, exposed, pavement, SkyWeatherMotion.z)
        * (1.0 - smoothstep(44.0, 86.0, distance));
    const GroundPool pool = groundPool(input.TexCoord, position.y, groundUp(dx, dy), SkyWeatherMotion.w, uvFootprint);
    const float standing = pool.cover * max(pavement, smoothstep(0.53, 0.86, exposed))
        * (1.0 - smoothstep(37.0, 66.0, distance));
    clip(max(film, standing) - 0.028);

    const RainRings rings = rainRings(position.xz, footprint, 0.83);
    const float2 wind = SkyWeatherWind.xy + float2(0.013, 0.008);
    const float2 alongWind = wind / max(0.001, length(wind));
    const float2 acrossWind = float2(alongWind.y, -alongWind.x);
    const float2 travel = SkyWeatherWind.zw * 0.075;
    const float2 local = position.xz - travel;
    const float phaseShift = terrainVariation(local * 5.2 + 13.8) * 6.1;
    const float wavePhase = dot(local, alongWind) * 29.0 + phaseShift + SkyWeatherMotion.x * 2.3;
    const float crossPhase = dot(local, acrossWind * 12.0 - alongWind * 17.0) + phaseShift * 0.77;
    const float resolved = 1.0 - smoothstep(0.012, 0.054, footprint);
    const float2 windRipples = (sin(wavePhase) * alongWind + sin(crossPhase) * acrossWind * 0.31) * resolved * 0.010;
    const float ringFilm = max(pavement, smoothstep(0.40, 0.85, exposed));
    const float2 waterSlope = rings.slope * 0.063 + windRipples;
    const float3 waterNormal = normalize(float3(waterSlope.x, 1.0, waterSlope.y));
    const float3 coatNormal = normalize(lerp(normal, roadNormal, road * 0.06)
        + float3(waterSlope.x, 0.0, waterSlope.y) * (0.65 * film * ringFilm));
    const float3 reflectNormal = normalize(lerp(coatNormal, waterNormal, saturate(standing * 1.8)));
    const float cosine = saturate(dot(reflectNormal, toEye));
    const float angleGain = pow(1.0 - cosine, 3.4);
    const float3 direction = reflect(-toEye, reflectNormal);
    float3 reflected = skyOnGround(direction);
    [branch]
    if (direction.y > 0.015 && direction.y < 0.86 && distance < 35.0
        && (standing > 0.08 || (film > 0.22 && angleGain > 0.24)))
    {
        const float3 origin = position + float3(0.0, lerp(0.028, 0.033 + pool.depth, standing), 0.0);
        const float4 scene = groundReflection(origin, direction);
        reflected = lerp(reflected, scene.rgb,
            scene.a * lerp(0.31, 0.96, saturate(standing * 1.8)) * (1.0 - smoothstep(22.0, 35.0, distance)));
    }

    const float3 wetSky = weatherMapFog(reflected, position);
    // Rough microsurfaces blur the sky and reflections. Keep the distinct
    // cloud shapes and object reflections primarily in actual standing water.
    const float3 diffuseSky = weatherMapFog(rainAirLight(direction) * 0.90, position);
    const float3 filmSky = lerp(wetSky, diffuseSky, 0.74 * (1.0 - saturate(standing * 1.8)));
    const float2 screenUV = input.Position.xy * SkyViewport.xy;
    const float3 substrate = OpaqueColor.SampleLevel(PaintSampler, screenUV, 0).rgb;
    const float3 grit = GravelRelief.SampleGrad(g_SamplerState, position.xz * 4.5, dx.xz * 4.5, dy.xz * 4.5).rgb;
    const float roughBreakup = lerp(0.80, 1.20, dot(grit, float3(0.30, 0.55, 0.15)));
    const float slick = smoothstep(0.25, 0.79, terrainVariation(position.xz * float2(1.8, 2.7) + 6.1));
    // A rough wet film has a broad overhead sheen even at foot-level viewing angles.
    // Fresnel still strengthens the reflection at grazing angles.
    const float coatGloss = ringFilm * lerp(0.56, 1.0, pavement);
    const float filmReflectance = saturate(film * roughBreakup
        * (lerp(0.045, 0.145, coatGloss) + slick * 0.060 * lerp(0.48, 1.0, pavement)
            + 0.32 * angleGain * lerp(0.65, 1.0, pavement)));

    float3 lamp = 0.0;
    [branch]
    if (StreetLightOptions.y > 0.0)
        lamp = streetWaterReflection(position, reflectNormal, toEye, lerp(0.55, 1.0, standing));

    const float3 splashLight = rainAirLight(direction);
    const float filmRing = film * ringFilm * rings.crest;
    const float3 coatedGround = lerp(substrate, filmSky + lamp, filmReflectance)
        + splashLight * (filmRing * 0.085 + rings.impact * film * 0.19);
    [branch]
    if (standing <= 0.002) return float4(coatedGround, 1.0);

    // Refraction is only a few pixels in a centimetre-deep puddle. Keep the
    // bottom visible at a steep angle and let the reflection dominate at grazing angles.
    const float poolBody = smoothstep(0.001, 0.008, pool.depth);
    const float2 shift = waterSlope * float2(17.0, -17.0) * SkyViewport.xy * poolBody;
    const float3 bottom = OpaqueColor.SampleLevel(PaintSampler, screenUV + shift, 0).rgb;
    const float3 transmitted = bottom * lerp(1.0.xxx, float3(0.78, 0.85, 0.85), poolBody);
    const float poolReflectance = lerp(filmReflectance, 0.34 + 0.60 * angleGain, poolBody);
    const float rippleLight = (0.016 * cos(wavePhase) + 0.006 * cos(crossPhase)) * resolved;
    const float waveEdge = rings.crest * 0.086 * lerp(0.50, 1.0, saturate(dot(rings.slope, direction.xz) * 4.0 + 0.5));
    const float3 water = lerp(transmitted, wetSky * (1.0 + rippleLight) + lamp, saturate(poolReflectance))
        + splashLight * (waveEdge + rings.impact * 0.037);
    return float4(lerp(coatedGround, water, standing), 1.0);
}

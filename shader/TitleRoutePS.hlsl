#include "common.hlsl"
#include "SkyColor.hlsli"
#include "TitleFieldSunset.hlsli"

float ripple(float phase)
{
    // 1画素に収まらない細波は弱め、列車の移動や遠景でのちらつきを抑える。
    const float coverage = 1.0 - smoothstep(0.48, 2.3, fwidth(phase));
    return sin(phase) * coverage;
}

float3 lakeColor(float3 world, float3 view, float shoreTravel)
{
    const float2 position = world.xz + float2(0, shoreTravel);
    const float time = SkyCycle.z;
    const float crosswind = sin(dot(position, float2(-0.22, 0.78)) - time * 0.52);
    const float swell = ripple(dot(position, float2(0.75, 0.43)) + time * 0.92 + crosswind * 0.72);
    const float chop = ripple(dot(position, float2(2.55, -1.1)) + time * 1.63 + crosswind * 1.10);
    const float fine = ripple(dot(position, float2(8.1, 2.8)) + time * 3.24 + crosswind * 1.35);
    const float2 slope = swell * float2(0.029, 0.020)
        + chop * float2(0.032, -0.024) + fine * float2(0.025, 0.013);
    const float3 normal = normalize(float3(slope.x, 1, slope.y));
    const float3 reflected = reflect(-view, normal);
    const float grazing = 1.0 - saturate(dot(normal, view));
    const float fresnel = 0.06 + 0.88 * grazing * grazing * grazing;

    // 本編と同じ空の色を映し、遠い水際では対岸の暗い色を重ねる。
    const float3 sky = srgbToLinear(clearSky(reflected));
    const float bankDistance = max(0.0, 225.0 - abs(world.x));
    const float heightAtBank = max(0.0, reflected.y) * bankDistance / max(0.25, abs(reflected.x));
    const float bankReflection = (1.0 - smoothstep(1.0, 7.0, heightAtBank))
        * smoothstep(0.0, 0.1, reflected.y);
    const float3 reflection = lerp(sky * float3(0.62, 0.72, 0.80), float3(0.078, 0.106, 0.085), bankReflection * 0.58);
    const float3 body = float3(0.034, 0.107, 0.155) * (1.0 + 0.18 * swell + 0.13 * chop);
    float3 water = lerp(body, reflection, fresnel);

    // 太陽の方向に沿って伸びる光と、細波で分かれる明るい反射を加える。
    const float2 sunAcross = normalize(float2(-SkySun.z, SkySun.x));
    const float across = dot(reflected.xz, sunAcross);
    const float elevation = reflected.y - max(0.015, SkySun.y);
    const float facing = saturate(dot(reflected.xz, SkySun.xz) * 2.0);
    const float warmStreak = exp2(-8.0 * across * across - 32.0 * elevation * elevation);
    const float core = exp2(-48.0 * across * across - 115.0 * elevation * elevation);
    const float sparkle = smoothstep(-0.28, 0.84, 0.55 * swell + 0.72 * chop + 0.3 * fine);
    const float sunlight = smoothstep(-0.035, 0.11, SkySun.y) * facing;
    water += float3(1.14, 0.57, 0.23) * sunlight
        * (0.29 * warmStreak + (0.19 + 0.65 * sparkle) * core);
    return water;
}

float3 shoreHaze(float3 color, float distance)
{
    const float3 haze = lerp(float3(0.24, 0.26, 0.25), FogColor.rgb, 0.2);
    return lerp(color, haze, 0.32 * smoothstep(65, 420, distance));
}

float3 shoreColor(float3 world, float fromWater, float distance, float shoreTravel)
{
    const float2 position = world.xz + float2(0, shoreTravel);
    const float patches = skyNoise(position * 0.062);
    const float shrubs = skyNoise(position * 0.24 + 17.0);
    const float3 scrub = lerp(float3(0.065, 0.103, 0.053), float3(0.179, 0.219, 0.094),
        saturate(0.69 * patches + 0.42 * shrubs));
    const float3 stones = lerp(float3(0.13, 0.104, 0.074), float3(0.31, 0.239, 0.146), shrubs);
    const float growth = smoothstep(1.5, 8.0, fromWater + 5.0 * (patches - 0.5));
    const float3 ground = lerp(stones, scrub, growth);
    return shoreHaze(ground * lerp(0.67, 1.0, smoothstep(0.0, 1.6, fromWater)), distance);
}

float3 paddyColor(PS_IN pixel, float3 toEye, float distance)
{
    const float2 field = pixel.TexCoord * 8.0;
    const float broad = skyNoise(field * 0.27);
    const float grain = lerp(skyNoise(field * 2.8), 0.5, smoothstep(12, 50, distance));
    const float3 mud = pixel.Diffuse.rgb * (0.64 + 0.38 * broad + 0.26 * grain);
    if (pixel.Diffuse.a < 0.5)
        return lerp(mud * float3(0.61, 0.63, 0.52), float3(0.22, 0.12, 0.065), smoothstep(60, 360, distance));

    const float time = SkyCycle.z;
    const float one = ripple(dot(field, float2(1.3, 2.9)) + 1.1 * time);
    const float two = ripple(dot(field, float2(-4.9, 1.6)) - 1.7 * time + 4.0 * broad);
    const float3 normal = normalize(float3(0.008 * one + 0.006 * two, 1.0, 0.014 * one - 0.008 * two));
    const float3 view = toEye / max(0.001, distance);
    float3 reflected = reflect(-view, normal);
    reflected.y = max(0.002, reflected.y);
    const float grazing = 1.0 - saturate(dot(view, normal));
    const float reflectance = 0.035 + 0.94 * pow(grazing, 5.0);
    const float3 sky = fieldSunset(reflected, 0.55);
    const float facing = saturate(dot(normalize(reflected.xz), normalize(SkySun.xz)));
    const float across = dot(reflected.xz, normalize(float2(-SkySun.z, SkySun.x)));
    const float elevation = reflected.y - SkySun.y;
    const float glitter = smoothstep(-0.45, 0.65, 0.7 * one + 0.55 * two);
    const float streak = exp2(-240.0 * across * across - 38.0 * elevation * elevation) * pow(facing, 24.0);
    const float shaft = exp2(-1250.0 * across * across - 110.0 * elevation * elevation) * pow(facing, 24.0);
    const float3 sun = float3(1.9, 0.65, 0.087) * (0.13 * streak + (0.32 + 0.63 * glitter) * shaft);
    const float bank = 1.0 - smoothstep(0.015, 0.134, reflected.y);
    const float3 reflection = lerp(sky * float3(0.74, 0.78, 0.83), float3(0.063, 0.055, 0.080),
        bank * (0.77 - 0.31 * broad));
    return lerp(mud * 0.29, reflection, reflectance)
        + sun * (0.28 + 0.72 * reflectance) * smoothstep(-0.02, 0.06, SkySun.y);
}

float4 main(PS_IN pixel) : SV_TARGET
{
    const float3 world = pixel.WorldPosition.xyz;
    const float phase = Material.Emission.y;
    if (Material.Emission.x > 1.5)
        return float4(2.4, 2.03, 1.55, Material.Emission.z);

    if (Material.Emission.x > 0.5)
    {
        clip(world.z - Material.Emission.z);
        const float z = world.z + phase;
        const float joint = smoothstep(0.94, 0.99, frac(z * 0.25));
        const float grain = 0.5 + 0.5 * sin(z * 13.7 + world.y * 22.4) * sin(z * 8.3 - world.y * 17.6);
        return float4(float3(0.040, 0.038, 0.035) * (0.8 + grain * 0.24 - joint * 0.28), 1);
    }

    const float3 toEye = CameraPosition.xyz - world;
    const float distance = length(toEye);
    if (Material.Emission.x < -0.5)
        return float4(paddyColor(pixel, toEye, distance), 1);
    if (pixel.TexCoord.y > 2.5)
        return float4(shoreHaze(pixel.Diffuse.rgb, distance), 1);
    if (pixel.TexCoord.y > 1.5)
        return float4(shoreColor(world, pixel.TexCoord.x, distance, phase), 1);
    if (pixel.TexCoord.y < 0.5)
    {
        const float grain = sin(world.x * 0.42 + world.z * 0.13) * sin(world.z * 0.71);
        const float3 color = float3(0.25, 0.21, 0.11);
        return float4(lerp(color * (0.88 + 0.12 * grain), FogColor.rgb, 0.50 * saturate(distance / 380)), 1);
    }
    return float4(lakeColor(world, toEye / max(0.001, distance), phase), 1);
}

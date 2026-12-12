#ifndef TITLE_FIELD_SUNSET_HLSLI
#define TITLE_FIELD_SUNSET_HLSLI

// SkyColor.hlsli supplies the filtered value noise and the current sun direction.
float3 fieldSunset(float3 ray, float detail)
{
    const float altitude = max(0.0, ray.y);
    const float sunFacing = saturate(dot(ray, SkySun.xyz));
    const float belt = exp2(-altitude * 11.0);
    const float3 upper = lerp(float3(0.155, 0.21, 0.36), float3(0.055, 0.096, 0.21), saturate(altitude));
    const float3 horizon = lerp(float3(0.46, 0.17, 0.14), float3(1.42, 0.35, 0.057), pow(sunFacing, 5.0));
    float3 sky = lerp(upper, horizon, belt);
    const float scattering = altitude - 0.105;
    sky += float3(0.51, 0.17, 0.055) * exp2(-74.0 * scattering * scattering) * sunFacing;

    const float sunAngle = length(ray - SkySun.xyz);
    sky += float3(1.03, 0.34, 0.053) * exp2(-19.0 * sunAngle);
    sky += float3(1.62, 0.62, 0.13) * exp2(-113.0 * sunAngle);

    // The direct sky and its paddy reflection use the same cloud coverage.
    const float2 uv = ray.xz / (0.13 + altitude) * float2(6.0, 4.6)
        + SkyCycle.z * float2(0.026, -0.013);
    const float2x2 turn = float2x2(0.8, -0.6, 0.6, 0.8);
    const float large = skyNoise(uv);
    const float2 folded = mul(turn, uv) * 2.49 + large * float2(1.4, -0.9);
    const float medium = skyNoise(folded + 13.6);
    const float small = lerp(0.5, skyNoise(mul(turn, folded) * 2.37 - 5.0), detail);
    const float fine = skyNoise(folded * 5.2 + small * 1.3);
    const float density = large * 0.49 + medium * 0.29 + small * 0.15 + fine * 0.07;
    const float cloud = smoothstep(0.46, 0.69, density) * smoothstep(0.004, 0.08, altitude);
    const float edge = (smoothstep(0.43, 0.54, density) - smoothstep(0.57, 0.72, density))
        * smoothstep(0.008, 0.075, altitude);
    const float light = pow(sunFacing, 9.0);
    const float3 shade = lerp(float3(0.095, 0.093, 0.172), float3(0.29, 0.094, 0.066), light);
    const float sunEdge = saturate(0.48 + 3.8 * (large - skyNoise(uv + SkySun.xz * 0.14)));
    sky = lerp(sky, shade * (0.68 + 0.55 * small), cloud * 0.92);
    sky += float3(0.93, 0.29, 0.061) * edge * (0.22 + 0.78 * light) * (0.38 + sunEdge);
    return sky;
}

#endif

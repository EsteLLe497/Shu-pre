#ifndef STREET_LIGHTING_HLSLI
#define STREET_LIGHTING_HLSLI

struct StreetLight
{
    float4 positionRange; // xyz: lens position, w: squared range
    float4 colorPower; // rgb: linear light color, w: strength at this time of day
    float4 directionCone; // xyz: beam direction, w: cosine of the outer half angle
};

cbuffer StreetLighting : register(b10)
{
    float4 StreetLightOptions; // x: active light count, y: night weight
    StreetLight StreetLights[24];
};

float3 streetIrradiance(float3 position, float3 normal)
{
    float3 irradiance = 0.0;
    [loop]
    for (int i = 0; i < min(int(StreetLightOptions.x), 24); ++i)
    {
        const StreetLight lamp = StreetLights[i];
        const float3 offset = position - lamp.positionRange.xyz;
        const float distanceSquared = dot(offset, offset);
        if (distanceSquared >= lamp.positionRange.w) continue;

        const float3 ray = offset * rsqrt(max(distanceSquared, 0.0001));
        const float facing = saturate(-dot(ray, normal));
        const float outer = lamp.directionCone.w;
        const float beam = smoothstep(outer, lerp(outer, 1.0, 0.37), dot(ray, lamp.directionCone.xyz));
        const float edge = 1.0 - distanceSquared / lamp.positionRange.w;
        const float falloff = edge * edge / (1.0 + 0.055 * distanceSquared);
        irradiance += lamp.colorPower.rgb * (lamp.colorPower.w * facing * beam * falloff);
    }
    return irradiance;
}

float3 streetLensEmission(float3 position)
{
    float3 emission = 0.0;
    float closest = 0.09;
    [loop]
    for (int i = 0; i < min(int(StreetLightOptions.x), 24); ++i)
    {
        const StreetLight lamp = StreetLights[i];
        const float3 offset = position - lamp.positionRange.xyz;
        const float distanceSquared = dot(offset, offset);
        if (distanceSquared >= closest) continue;
        closest = distanceSquared;
        emission = lamp.colorPower.rgb * (2.4 * (1.0 - exp2(-lamp.colorPower.w)));
    }
    return emission;
}
#endif

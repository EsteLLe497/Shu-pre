#ifndef SKY_FRAME_HLSLI
#define SKY_FRAME_HLSLI

cbuffer SkyFrame : register(b13)
{
    float4 SkySun;    // xyz: toward the sun, w: direct sunlight strength
    float4 SkyMoon;   // xyz: toward the moon, w: visible moonlight
    float4 SkyCycle;  // daylight, twilight, cloud travel time, active
    float4 SkyCloudWind; // inverse horizontal wind rotation, cosine and sine
    float4 SkySidereal;  // sidereal cosine and sine, latitude sine and cosine
    float4 SkyAircraftRoute;   // heading XZ, altitude, cross-track offset
    float4 SkyAircraftFlight;  // along-track position, speed, age, trail lifetime
    float4 SkyAircraftShape;   // length, visibility, flight duration, unused
};

float3 skySceneTint()
{
    float3 tint = lerp(float3(0.34, 0.41, 0.56), 1.0, SkyCycle.x);
    tint += SkyCycle.y * float3(0.18, 0.085, 0.015);
    return lerp(1.0, tint, SkyCycle.w);
}

float3 nightAir(float3 color, float3 eye, float3 world)
{
    [branch]
    if (SkyCycle.w > 0.0 && SkyCycle.x < 0.35)
    {
        float3 offset = world - eye;
        float distanceInAir = length(offset);
        float height = max(0.0, (world.y + eye.y) * 0.5);
        float density = exp2(-height / 55.0);
        float depth = max(0.0, distanceInAir - 18.0) * 0.0068 * density;
        float haze = (1.0 - exp2(-depth)) * (1.0 - smoothstep(0.0, 0.35, SkyCycle.x));
        float moonward = saturate(dot(offset, SkyMoon.xyz) / max(distanceInAir, 0.001));
        float3 scattering = float3(0.105, 0.151, 0.245)
            + float3(0.042, 0.058, 0.086) * pow(moonward, 5.0) * SkyMoon.w;
        color = lerp(color, scattering, haze);
    }
    return color;
}

#endif

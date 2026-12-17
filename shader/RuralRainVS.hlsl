#include "common.hlsl"
#include "SkyFrame.hlsli"

float randomDrop(uint value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    value ^= value >> 16;
    return float(value & 0x00ffffffu) / 16777216.0;
}

void main(uint vertex : SV_VertexID, uint instance : SV_InstanceID,
    out float4 position : SV_POSITION, out float2 profile : TEXCOORD0,
    out float strength : TEXCOORD1, nointerpolation out float3 dropPosition : TEXCOORD2,
    nointerpolation out float kind : TEXCOORD3)
{
    const uint seed = instance * 6u;
    const float3 size = float3(36.0, 25.0, 36.0);
    const float rate = randomDrop(seed + 3u);
    const float fallSpeed = lerp(7.0, 12.0, rate);
    const float3 velocity = float3(SkyWeatherWind.x, -fallSpeed, SkyWeatherWind.y);
    const float3 drift = float3(SkyWeatherWind.z, -SkyWeatherMotion.x * fallSpeed, SkyWeatherWind.w);
    const float3 seedPosition = float3(randomDrop(seed), randomDrop(seed + 1u), randomDrop(seed + 2u)) * size;
    const float3 centered = (frac((seedPosition + drift - CameraPosition.xyz) / size + 0.5) - 0.5) * size;
    const float3 head = centered + CameraPosition.xyz;
    dropPosition = head;
    kind = 0.0;
    const float3 tail = head - velocity * lerp(0.018, 0.043, rate * 0.42 + randomDrop(seed + 4u) * 0.58);
    const float4 headClip = mul(mul(float4(head, 1.0), View), Projection);
    const float4 tailClip = mul(mul(float4(tail, 1.0), View), Projection);

    const float2 inverseSize = SkyViewport.xy;
    const float2 motion = (headClip.xy / max(headClip.w, 0.2) - tailClip.xy / max(tailClip.w, 0.2)) / inverseSize;
    const float inverseLength = rsqrt(max(dot(motion, motion), 0.01));
    const float2 side = float2(-motion.y, motion.x) * inverseLength;
    const float headSide = (vertex == 1u || vertex == 4u || vertex == 5u) ? 1.0 : -1.0;
    const bool useTail = vertex == 2u || vertex == 3u || vertex == 5u;
    position = useTail ? tailClip : headClip;
    position.xy += side * inverseSize * headSide * position.w * lerp(1.35, 3.05, rate);
    profile = float2(headSide, useTail ? 1.0 : 0.0);

    const float depth = min(headClip.w, tailClip.w);
    const float edge = max(abs(centered.x / size.x), max(abs(centered.y / size.y), abs(centered.z / size.z)));
    strength = smoothstep(0.65, 2.2, depth) * (1.0 - smoothstep(9.0, 24.0, depth))
        * (1.0 - smoothstep(0.39, 0.5, edge)) * lerp(0.51, 1.12, randomDrop(seed + 5u));
}

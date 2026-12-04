#include "common.hlsl"
#include "SkyFrame.hlsli"

struct GuideVertex
{
    float4 position : SV_POSITION;
    noperspective float3 profile : TEXCOORD0; // pixel offsets for a marker or across and end distances for a line
    float visibility : TEXCOORD1;
    nointerpolation float marker : TEXCOORD2;
};

float3 worldDirection(float3 equatorial)
{
    const float meridian = equatorial.x * SkySidereal.x + equatorial.z * SkySidereal.y;
    const float east = equatorial.z * SkySidereal.x - equatorial.x * SkySidereal.y;
    const float up = meridian * SkySidereal.w + equatorial.y * SkySidereal.z;
    const float north = equatorial.y * SkySidereal.w - meridian * SkySidereal.z;
    return float3(east * SkyOrientation.x + north * SkyOrientation.y, up,
        north * SkyOrientation.x - east * SkyOrientation.y);
}

bool clipLine(float2 distance, inout float2 limits)
{
    if (max(distance.x, distance.y) <= 0.0) return false;
    if (distance.x < 0.0)
        limits.x = max(limits.x, distance.x / (distance.x - distance.y));
    else if (distance.y < 0.0)
        limits.y = min(limits.y, distance.x / (distance.x - distance.y));
    return limits.x < limits.y;
}

GuideVertex main(float4 from : POSITION0, float3 to : POSITION1, uint vertexId : SV_VertexID)
{
    GuideVertex result = (GuideVertex)0;
    result.position = float4(2.0, 2.0, 1.0, 1.0);
    const float3 worldFrom = worldDirection(from.xyz);
    const float3 viewFrom = mul(worldFrom, (float3x3)View);
    const float2 projectionScale = float2(Projection[0][0], Projection[1][1]);
    const float2 ndcPerPixel = 2.0 * SkyViewport.xy;
    const bool atEnd = vertexId == 2 || vertexId == 3 || vertexId == 5;
    const float side = (vertexId == 1 || vertexId == 4 || vertexId == 5) ? 1.0 : -1.0;

    [branch]
    if (from.w > 0.5)
    {
        if (worldFrom.y <= 0.015 || viewFrom.z <= 0.05) return result;
        const float2 pixelOffset = 5.0 * float2(atEnd ? 1.0 : -1.0, side);
        const float2 ndc = viewFrom.xy / viewFrom.z * projectionScale + pixelOffset * ndcPerPixel;
        result.position = float4(ndc, 1.0, 1.0);
        result.profile = float3(pixelOffset, 0.0);
        result.visibility = smoothstep(0.015, 0.12, worldFrom.y);
        result.marker = 1.0;
        return result;
    }

    const float3 worldTo = worldDirection(to);
    const float3 viewTo = mul(worldTo, (float3x3)View);
    const float2 altitude = float2(worldFrom.y, worldTo.y);
    float2 limits = float2(0.0, 1.0);
    // Clip before projection, including when one star is behind the camera.
    if (!clipLine(altitude - 0.015, limits)) return result;
    if (!clipLine(float2(viewFrom.z, viewTo.z) - 0.05, limits)) return result;

    const float3 a = lerp(viewFrom, viewTo, limits.x);
    const float3 b = lerp(viewFrom, viewTo, limits.y);
    const float2 ndcFrom = a.xy / a.z * projectionScale;
    const float2 ndcTo = b.xy / b.z * projectionScale;
    const float2 deltaPixels = (ndcTo - ndcFrom) / ndcPerPixel;
    const float lengthPixels = length(deltaPixels);
    const float2 perpendicular = float2(-deltaPixels.y, deltaPixels.x) / max(lengthPixels, 0.01);
    const float across = 2.5 * side;
    const float2 ndc = (atEnd ? ndcTo : ndcFrom) + perpendicular * across * ndcPerPixel;

    result.position = float4(ndc, 1.0, 1.0);
    result.profile = float3(across, atEnd ? lengthPixels : 0.0, atEnd ? 0.0 : lengthPixels);
    result.visibility = smoothstep(0.015, 0.12, lerp(altitude.x, altitude.y, atEnd ? limits.y : limits.x));
    return result;
}

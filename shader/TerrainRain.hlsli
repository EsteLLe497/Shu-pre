#ifndef TERRAIN_RAIN_HLSLI
#define TERRAIN_RAIN_HLSLI

Texture2D<float4> RainPuddleSites : register(t9);

float terrainVariation(float2 p)
{
    const float2 cell = floor(p);
    float2 w = frac(p);
    w = w * w * (3.0 - 2.0 * w);
    float4 n = frac((cell.x + float4(0.0, 1.0, 0.0, 1.0)) * 0.1031
                  + (cell.y + float4(0.0, 0.0, 1.0, 1.0)) * 0.11369);
    n = frac(n * (n + 19.19) * (n + 43.17));
    return lerp(lerp(n.x, n.y, w.x), lerp(n.z, n.w, w.x), w.y);
}

// Resolve the saved brush weights with world-space clumps. The extremes of
// the brush and its total opacity stay intact, including old map paint data.
float2 terrainPaintBlend(float2 weights, float2 ground, float footprint)
{
    const float opacity = saturate(weights.x + weights.y);
    const float weight = weights.y / max(opacity, 0.0001);
    const float cover = smoothstep(0.09, 0.91, weight);
    const float patches = terrainVariation(ground * float2(1.72, 2.49) + 5.4);
    const float tips = terrainVariation(ground * float2(7.9, 10.2) - 11.7);
    const float resolved = 1.0 - smoothstep(0.029, 0.137, footprint);
    const float clumps = (patches - 0.5) * 1.55 + (tips - 0.5) * 0.94 * resolved;
    const float grass = cover + clumps * cover * (1.0 - cover) * 2.2;
    const float brush = opacity + clumps * opacity * (1.0 - opacity) * (2.0 * weight - 1.0);
    return saturate(float2(brush, grass));
}

struct GroundPool
{
    float cover;
    float depth;
};

GroundPool groundPool(float2 uv, float height, float geometricUp, float water, float uvFootprint)
{
    GroundPool pool = (GroundPool)0;
    [branch]
    if (water > 0.16 && geometricUp > 0.9962)
    {
        uint width, rows;
        RainPuddleSites.GetDimensions(width, rows);
        const float2 dimensions = float2(width, rows);
        const float2 grid = saturate(uv) * dimensions;
        const int2 cell = min(int2(grid), max(int2(width, rows) - 1, 0));
        const float4 site = RainPuddleSites.Load(int3(cell, 0));
        [branch]
        if (site.w > 0.0)
        {
            const float fill = smoothstep(0.16, 0.72, water);
            const float depth = site.z + site.w * fill - height;
            const float shape = rainHash(float2(cell) + 29.3);
            const float angle = shape * 6.2831853;
            float sine, cosine;
            sincos(angle, sine, cosine);
            const float2 offset = grid - float2(cell) - site.xy;
            const float2 local = float2(dot(offset, float2(cosine, sine)), dot(offset, float2(-sine, cosine)));
            const float2 bank = local / float2(0.327, lerp(0.17, 0.29, shape));
            const float2 skew = float2(0.17 * bank.y * bank.y, -0.22 * bank.x * bank.x + 0.11 * bank.x);
            const float distortion = terrainVariation(local * 7.0 + float2(cell) * 7.0) - 0.5;
            const float shoreline = length(bank + skew) + distortion * 0.31;
            const float radius = lerp(0.33, 0.94, fill);
            const float edge = clamp(uvFootprint * max(width, rows) * 3.1, 0.023, 0.095);
            const float shore = 1.0 - smoothstep(radius - edge, radius, shoreline);
            pool.cover = smoothstep(0.0005, 0.006, depth) * shore * smoothstep(0.9962, 0.9995, geometricUp);
            pool.depth = max(0.0, depth) * smoothstep(0.00, 0.16, radius - shoreline);
        }
    }
    return pool;
}

float groundUp(float3 dx, float3 dy)
{
    const float3 face = cross(dx, dy);
    return abs(face.y) * rsqrt(max(dot(face, face), 1e-18));
}

float rainFilm(float2 ground, float exposed, float pavement, float wetness)
{
    const float broad = terrainVariation(ground * float2(1.06, 1.66) + 8.5);
    const float local = terrainVariation(ground * float2(3.1, 2.21) - 14.7);
    const float coating = smoothstep(0.20, 0.78, broad * 0.70 + local * 0.30);
    const float retention = lerp(0.13, 0.74, smoothstep(0.23, 0.89, exposed));
    // Wet asphalt has a continuous thin film. Fine variation changes the sheen
    // but should never leave patches of seemingly dry aggregate during heavy rain.
    return wetness * max(pavement, retention) * lerp(0.60, 1.0, coating);
}

#endif


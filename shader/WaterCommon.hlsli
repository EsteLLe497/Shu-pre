#ifndef WATER_COMMON_HLSLI
#define WATER_COMMON_HLSLI

Texture2D<float> TerrainHeight : register(t5);
Texture2D<float2> BasinMask : register(t6);

cbuffer WaterFrame : register(b7)
{
    matrix InverseViewProjection;
    matrix ViewProjection;
    float ReflectionStrength;
    float HasSceneDepth;
    float HasSceneColor;
    float WaterFramePadding;
    float4 TerrainGrid;
    float4 WaterVolume;
    float4 WaterChannel;
    // Entry zero is painted water, followed by up to 64 filled basins.
    float4 PondAppearances[65];
};

bool waterGridCell(float2 world, out int2 cell, out float2 fraction)
{
    uint width, rows;
    BasinMask.GetDimensions(width, rows);
    float2 limit = float2(width, rows);
    float2 raw = (world - TerrainGrid.xy) / TerrainGrid.zw;
    float2 grid = clamp(raw, 0.0, limit);
    cell = int2(min(grid, limit - 1.0));
    fraction = grid - cell;
    return all(raw >= 0.0) && all(raw <= limit);
}

uint basinIndex(int2 cell, bool lowerTriangle)
{
    float2 indices = BasinMask.Load(int3(cell, 0));
    return (uint)round((lowerTriangle ? indices.x : indices.y) * 255.0);
}

float terrainAt(float2 world, out uint basin)
{
    int2 cell;
    float2 f;
    bool inside = waterGridCell(world, cell, f);
    bool lowerTriangle = f.x + f.y <= 1.0;
    basin = inside ? basinIndex(cell, lowerTriangle) : 0;
    float right = TerrainHeight.Load(int3(cell + int2(1, 0), 0));
    float bottom = TerrainHeight.Load(int3(cell + int2(0, 1), 0));
    float corner = TerrainHeight.Load(int3(cell + (lowerTriangle ? int2(0, 0) : int2(1, 1)), 0));
    float ground = lowerTriangle ? corner + dot(f, float2(right, bottom) - corner)
        : corner + dot(1.0 - f, float2(bottom, right) - corner);
    return inside ? ground : 1000000.0;
}

#endif

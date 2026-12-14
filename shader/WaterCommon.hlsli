#ifndef WATER_COMMON_HLSLI
#define WATER_COMMON_HLSLI

Texture2D<float> TerrainHeight : register(t5);
Texture2D<float4> BasinMask : register(t6);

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
    float2 indices = BasinMask.Load(int3(cell, 0)).xy;
    return (uint)round((lowerTriangle ? indices.x : indices.y) * 255.0);
}

float terrainCellHeight(int2 cell, float2 f)
{
    bool lowerTriangle = f.x + f.y <= 1.0;
    float right = TerrainHeight.Load(int3(cell + int2(1, 0), 0));
    float bottom = TerrainHeight.Load(int3(cell + int2(0, 1), 0));
    float corner = TerrainHeight.Load(int3(cell + (lowerTriangle ? int2(0, 0) : int2(1, 1)), 0));
    return lowerTriangle ? corner + dot(f, float2(right, bottom) - corner)
        : corner + dot(1.0 - f, float2(bottom, right) - corner);
}

float terrainAt(float2 world, out uint basin)
{
    int2 cell;
    float2 f;
    bool inside = waterGridCell(world, cell, f);
    bool lowerTriangle = f.x + f.y <= 1.0;
    basin = inside ? basinIndex(cell, lowerTriangle) : 0;
    return inside ? terrainCellHeight(cell, f) : 1000000.0;
}

float oceanOffshoreDistance(float2 world, float edge)
{
    uint width = 0, rows = 0;
    BasinMask.GetDimensions(width, rows);
    float2 raw = (world - TerrainGrid.xy) / TerrainGrid.zw;
    float2 stepSize = abs(TerrainGrid.zw);
    float2 fromStart = -raw * stepSize;
    float2 fromEnd = (raw - float2(width, rows)) * stepSize;
    return edge == 1.0 ? fromStart.y : (edge == 2.0 ? fromEnd.x : (edge == 3.0 ? fromEnd.y : fromStart.x));
}

float oceanBed(float2 world, float edge, out float coverage)
{
    int2 cell;
    float2 f;
    bool inside = waterGridCell(world, cell, f);
    float ground = terrainCellHeight(cell, f);
    float offshore = oceanOffshoreDistance(world, edge);
    float4 mask = BasinMask.Load(int3(cell, 0));
    coverage = inside ? (f.x + f.y <= 1.0 ? mask.z : mask.w) : (offshore > 0.0 ? 1.0 : 0.0);
    return ground - min(60.0, max(0.0, offshore) * 0.22);
}

#endif

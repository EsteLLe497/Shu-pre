#include "common.hlsl"
#include "foliageWind.hlsli"

PS_IN main(VS_IN input, float4 row0 : INSTANCEWORLD0, float4 row1 : INSTANCEWORLD1,
    float4 row2 : INSTANCEWORLD2, float4 row3 : INSTANCEWORLD3)
{
    PS_IN output = (PS_IN)0;
    float4x4 model = float4x4(row0, row1, row2, row3);
    float4 position = mul(input.Position, model);
    float3 bentNormal = normalize(mul(float4(input.Normal.xyz, 0.0), model).xyz);
    applyFoliageWind(input.Position.xyz, model, position.xyz, bentNormal);
    output.Position = mul(mul(position, View), Projection);
    output.WorldPosition = position;
    output.TexCoord = input.TexCoord;
    output.Diffuse = input.Diffuse * Material.Diffuse;

    // 通常描画と同じ法線を渡し、ピクセル単位で葉や地面の影を計算する。担当:ozawa souma        日付:2026/11/29
    output.Normal.xyz = bentNormal;
    return output;
}

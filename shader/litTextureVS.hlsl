
#include "common.hlsl"
#include "foliageWind.hlsli"


void main(in VS_IN In, out PS_IN Out)
{

    float4 position = mul(In.Position, World);
    float3 bentNormal = normalize(mul(float4(In.Normal.xyz, 0.0), World).xyz);
    applyFoliageWind(In.Position.xyz, World, position.xyz, bentNormal);
    Out.Position = mul(mul(position, View), Projection);
    Out.WorldPosition = position;
	Out.TexCoord = In.TexCoord;
	Out.Diffuse = In.Diffuse * Material.Diffuse;
	
    // 法線と素の色を渡し、照明は影の比較とまとめて計算する。担当:ozawa souma        日付:2026/11/29
    Out.Normal = float4(bentNormal, 0.0);
	
}


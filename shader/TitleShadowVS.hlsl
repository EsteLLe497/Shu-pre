// =========================================================
// ファイルの情報[TitleShadowVS.hlsl]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "common.hlsl"

// CPU側で更新済みの頂点を共有し、色描画と同じ姿勢の深度を出力する。
void main(in VS_IN input, out PS_IN output)
{
    float4 worldPosition = mul(input.Position, World);
    output.Position = mul(mul(worldPosition, View), Projection);
    output.WorldPosition = worldPosition;
    output.Normal = mul(float4(input.Normal.xyz, 0), World);
    output.TexCoord = input.TexCoord;
    output.Diffuse = input.Diffuse * Material.Diffuse;
}

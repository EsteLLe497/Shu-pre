// =========================================================
// ファイルの情報[TitleLandscapeGround.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include <d3d11.h>
#include <wrl/client.h>

// 田畑と畦道の区画を1枚の静的頂点バッファにまとめる。
class TitleLandscapeGround
{
public:
    bool init();
    void shutdown();
    void draw(float travel);

private:
    Microsoft::WRL::ComPtr<ID3D11Buffer> vertices;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> layout;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixelShader;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> grassTexture;
    unsigned int vertexCount = 0;
};

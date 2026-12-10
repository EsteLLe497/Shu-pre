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
    void drawLake(float shoreTravel);
    bool drawCoast(float travel);
    bool coastReady() const { return coastVertex && coastPixel && coastDetail && coastSampler && twoSided; }
    void drawTunnel(float front, float travel);
    void drawExitLight(float opacity);
    bool routeReady() const { return routeShader && twoSided && routeVertices; }

private:
    Microsoft::WRL::ComPtr<ID3D11Buffer> vertices;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> layout;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixelShader;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> grassTexture;
    Microsoft::WRL::ComPtr<ID3D11Buffer> routeVertices;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> routeShader;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> coastVertex;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> coastPixel;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> coastDetail;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> coastSampler;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> twoSided;
    bool initRoute();
    void initCoast();
    void drawRoute(unsigned int first, unsigned int count, float effect, float travel, float opacity);
    unsigned int vertexCount = 0;
    unsigned int lakeVertexCount = 0;
};

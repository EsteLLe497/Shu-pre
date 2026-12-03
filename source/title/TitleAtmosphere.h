// =========================================================
// ファイルの情報[TitleAtmosphere.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include "title/TitleAtmosphereSettings.h"
#include "editor/graphicsLab/LabLightSettings.h"
#include <d3d11.h>
#include <wrl/client.h>

class Camera;
class TitleTrain;
class TitleShadow;

class TitleAtmosphere
{
public:
    void update(float seconds, const TitleAtmosphereSettings& settings);
    void setLighting(const LabLightingFrame& frame);
    void draw(Camera& camera, TitleTrain& train, const TitleShadow& shadow,
        const TitleAtmosphereSettings& settings);
    void shutdown();
    bool ready() const { return available; }

private:
    bool initialize();
    bool resizeShafts(int divisor);
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> screenVertex, dustVertex;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> shaftsPixel, composePixel, dustPixel;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> shaftsTarget;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shaftsTexture;
    Microsoft::WRL::ComPtr<ID3D11BlendState> additiveBlend;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> noDepth;
    DirectX::XMFLOAT4 sunDirection{}, sunColor{};
    DirectX::XMFLOAT4X4 lightViewProjection{};
    double elapsed = 0;
    float shadowBias = 0.00018f;
    int shaftDivisor = 0;
    bool attempted = false;
    bool available = false;
};

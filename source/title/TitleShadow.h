// =========================================================
// ファイルの情報[TitleShadow.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include "title/TitleShadowSettings.h"
#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl/client.h>

class Camera;
class Heroine;
class TitleTrain;
struct LabLightingFrame;

// 車体の静的深度を共有し、現在のヒロインの姿勢だけを追加する。
class TitleShadow
{
public:
    bool draw(TitleTrain& train, Heroine& heroine, Camera& camera, const DirectX::XMFLOAT4& sun,
        LabLightingFrame* frame, const TitleShadowSettings& settings);
    void shutdown();
    bool ready() const { return active; }
    unsigned int cacheUpdates() const { return staticUpdates; }
    ID3D11ShaderResourceView* texture() const { return active ? shadowMap.Get() : nullptr; }
    ID3D11SamplerState* comparisonSampler() const { return sampler.Get(); }

private:
    bool initialize(int resolution);
    Microsoft::WRL::ComPtr<ID3D11Texture2D> staticTexture, dynamicTexture;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> staticDepth, dynamicDepth;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shadowMap;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> layout;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixelShader;
    DirectX::XMFLOAT4X4 cachedTrain{}, cachedViewProjection{};
    int mapResolution = 0;
    bool cacheValid = false;
    bool active = false;
    unsigned int staticUpdates = 0;
};

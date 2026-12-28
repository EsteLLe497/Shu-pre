#pragma once
#include "animation/SkirtCloth.h"
#include "title/TitleSettings.h"
#include <DirectXMath.h>
#include <d3d11.h>
#include <wrl/client.h>

class AnimationModel;

class TitleSeat
{
public:
    void bind(AnimationModel& model);
    void configure(const TitleSeatSettings& settings, DirectX::FXMMATRIX trainWorld,
        DirectX::CXMMATRIX heroineWorld);
    void update(AnimationModel& model, float seconds);
    void drawEditor(TitleSeatSettings& settings, DirectX::FXMMATRIX viewProjection);

    bool comparing = false;
    void closeComparison() { comparing = false; comparison = {}; }
    bool comparisonMenu(TitleSeatSettings& settings, DirectX::FXMMATRIX viewProjection);
    void drawBefore(AnimationModel& model);
    void drawAfter();

private:
    struct Comparison
    {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> before, after, depth;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> beforeView, afterView;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depthView;
        Microsoft::WRL::ComPtr<ID3D11Buffer> vertices;
        DirectX::XMFLOAT4X4 transform{};
        bool captured = false;
        bool prepare(ID3D11Texture2D* color, ID3D11Texture2D* z, unsigned vertexCount);
    } comparison;
    bool showPoints = true;
    bool penetrating(const aiVector3D& point) const;
    void drawPair() const;

    SkirtCloth cloth;
    DirectX::XMFLOAT4X4 world{};
    bool showShape = true;
    bool showLegs = false;
    void drawShape(DirectX::FXMMATRIX transform) const;
};

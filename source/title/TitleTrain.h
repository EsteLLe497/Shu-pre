// =========================================================
// ファイルの情報[TitleTrain.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include "framework/GameObject.h"
#include "title/TitleSeat.h"
#include <memory>
#include <d3d11.h>
#include <wrl/client.h>

namespace Scenery { struct Model; }

// 車内は静的GPUメッシュとして一度だけ読み込む。
class TitleTrain : public GameObject
{
public:
    TitleSeat seat;
    void Init() override;
    void Uninit() override;
    void Draw() override;
    bool ready() const { return static_cast<bool>(trainModel); }
    unsigned int missingTextures() const;
    void setWindowLight(float exterior, float coast) { windowLight = exterior; coastalLight = coast; }
    bool bindCabinLighting();
    static void unbindCabinLighting();
    void drawShadow();
    DirectX::XMFLOAT3 modelHalfExtents() const;

private:
    std::shared_ptr<Scenery::Model> trainModel;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> surfaceVertex;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> surfaceLayout;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> surfacePixel;
    Microsoft::WRL::ComPtr<ID3D11Buffer> surfaceConstants;
    float coastalLight = 0.0f;
    float windowLight = 1.0f;
};

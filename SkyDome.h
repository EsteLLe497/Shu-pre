#pragma once

#include "GameObject.h"
#include "RuralSkyLife.h"
#include <memory>
#include <wrl/client.h>

class SkyDome final : public GameObject
{
public:
    struct Clock
    {
        float hour = 9.5f;
        float dayMinutes = 12.0f;
        float cloudSeconds = 0.0f;
        bool runInEditor = false;
    };

    void Init() override;
    void Uninit() override;
    void Draw() override;
    void enableRuralFlights();
    void advance(float seconds, bool editing);
    void bindFrame() const;
    void drawBirds(DirectX::FXMMATRIX view, DirectX::CXMMATRIX projection) const;
    Clock& clock() { return m_clock; }

private:
    Clock m_clock;
    std::unique_ptr<RuralSkyLife> m_flights;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_frame;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertex;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixel;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_cloudDensity;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_cloudSampler;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_stars;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_milkyWay;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_starSampler;
};


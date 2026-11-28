#pragma once

#include <d3d11.h>
#include <DirectXMath.h>
#include <random>
#include <wrl/client.h>

class RuralSkyLife
{
public:
    void init();
    void advance(float seconds, bool daytime);
    void drawBirds(DirectX::FXMMATRIX view, DirectX::CXMMATRIX projection, float daylight) const;
    void aircraftFrame(DirectX::XMFLOAT4& route, DirectX::XMFLOAT4& flight, DirectX::XMFLOAT4& shape) const;

private:
    struct Schedule
    {
        float wait = 0.0f, age = 0.0f, duration = 0.0f;
        bool active() const { return age < duration; }
        bool ready(float seconds);
    };

    float range(float low, float high);
    void scheduleMorning();
    void startFlock();
    void startKite();
    void startAircraft();

    Schedule m_flock, m_kite, m_aircraft;
    DirectX::XMFLOAT2 m_flockCenter{}, m_kiteCenter{}, m_aircraftHeading{};
    float m_flockHeading = 0.0f, m_flockHeight = 0.0f, m_flockSize = 0.0f;
    int m_flockCount = 0;
    float m_kitePhase = 0.0f, m_kiteRadius = 0.0f, m_kiteHeight = 0.0f, m_kiteTurn = 0.0f;
    float m_aircraftHeight = 0.0f, m_aircraftSpeed = 0.0f, m_aircraftStart = 0.0f;
    float m_aircraftOffset = 0.0f, m_aircraftSize = 0.0f, m_trailLife = 0.0f;
    std::minstd_rand m_random;
    bool m_daytime = false;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertices;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_layout;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertex;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixel;
};

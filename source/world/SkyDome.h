#pragma once

#include "framework/GameObject.h"
#include "audio/audio.h"
#include "world/RuralSkyLife.h"
#include "world/RuralWeather.h"
#include "editor/graphicsLab/LabLightSettings.h"
#include <memory>
#include <vector>
#include <wrl/client.h>

class SkyDome final : public GameObject
{
public:
    struct Clock
    {
        static constexpr float maxDayMinutes = 60.0f;
        float hour = 8.75f;
        float dayMinutes = maxDayMinutes;
        float cloudSeconds = 0.0f;
        bool runInEditor = false;
        bool labSunDirection = false;
        bool showConstellations = false;
        bool photographicDaySky = true;
        float orientationYaw = 0.0f; // Optional scene orientation; the rural map keeps zero.
        float summerSun = 1.0f;
        float townAtmosphere = 1.0f;
        float clearSummerSky = 1.0f;
        float fieldSunset = 0.0f;
        float sunsetBloom = 0.0f;
        float sunsetSpread = 0.0f; // Positive for the title's solar halo and cabin shadows.
        LabLightSettings lighting = makeRuralSummerLighting();
    };

    void Init() override;
    void Uninit() override;
    void Draw() override;
    void enableRuralFlights();
    void enableWeather();
    void advance(float seconds, bool editing);
    void skipToHour(float hour);
    DirectX::XMFLOAT4 bindFrame() const;
    DirectX::XMFLOAT4 sunDirection() const;
    void drawBirds(DirectX::FXMMATRIX view, DirectX::CXMMATRIX projection) const;
    void drawRain(const Vector3& eye);
    void updateWeatherAudio(bool muted);
    LabLightSettings weatherLighting() const;
    bool raining() const { return m_weather && m_weather->frame().rain >= 0.015f; }
    RuralWeather* weather() { return m_weather.get(); }
    Clock& clock() { return m_clock; }

private:
    void initConstellations(ID3D11Device* device);
    void drawConstellations(ID3D11DeviceContext* context) const;
    void updateRainImpacts(const Vector3& eye);
    void updateRainDrips(const Vector3& eye);

    struct RainImpact
    {
        DirectX::XMFLOAT4 hit;          // world position and the impact time
        DirectX::XMFLOAT4 appearance;   // lifetime, starting angle, size, on water
    };
    static constexpr unsigned int maxRainImpacts = 208;

    Clock m_clock;
    std::unique_ptr<RuralSkyLife> m_flights;
    std::unique_ptr<RuralWeather> m_weather;
    std::unique_ptr<Audio> m_rainSound, m_thunderSound;
    bool m_thunderDue = false;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_rainVertex;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_rainPixel;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_rainDepth;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_rainRasterizer;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_splashVertex;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_dripVertex;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_splashLayout;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_splashInstances;
    std::vector<RainImpact> m_rainImpacts;
    std::vector<RainImpact> m_rainDrips;
    std::vector<DirectX::XMFLOAT4> m_dripAnchors;
    Vector3 m_dripEye{0.0f, 0.0f, 0.0f};
    float m_dripsSampleTime = -1.0f;
    std::minstd_rand m_splashRandom{77491u};
    float m_lastRainImpactTime = 0.0f, m_impactCarry = 0.0f;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_frame;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertex;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixel;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_cloudDensity;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_cloudSampler;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_stars;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_milkyWay;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_lunarAlbedo;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_starSampler;
    UINT m_constellationInstanceCount = 0;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_constellationGeometry;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> m_constellationLayout;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_constellationVertex;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_constellationPixel;
};


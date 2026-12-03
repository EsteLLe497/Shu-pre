#include "framework/main.h"
#include "graphics/renderer.h"
#include "world/SkyDome.h"

#include <algorithm>
#include <cmath>
#include <d3dcompiler.h>

using Microsoft::WRL::ComPtr;

namespace
{
    constexpr UINT skySlot = 13;
    constexpr UINT cloudDensitySlot = 8;
    constexpr UINT cloudSamplerSlot = 4;
    constexpr UINT starAtlasSlot = 19;
    constexpr UINT milkyWayAtlasSlot = 20;
    constexpr UINT starSamplerSlot = 6;
    constexpr float latitude = 35.0f * XM_PI / 180.0f;
    // Local sidereal angle for 21:00 JST on August 15 near 139.7 degrees east.
    constexpr float summerSiderealAngle = 283.61f * XM_PI / 180.0f;

    struct SkyFrame
    {
        XMFLOAT4 sun;
        XMFLOAT4 moon;
        XMFLOAT4 cycle;
        XMFLOAT4 cloudWind;
        XMFLOAT4 sidereal;
        XMFLOAT4 aircraftRoute;
        XMFLOAT4 aircraftFlight;
        XMFLOAT4 aircraftShape;
        XMFLOAT4 summerLighting;
    };

    float smooth(float low, float high, float value)
    {
        const float t = std::clamp((value - low) / (high - low), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    XMFLOAT4 celestialDirection(float hour, float declination)
    {
        const float rotation = (hour - 12.0f) * XM_PI / 12.0f;
        const float east = -std::cos(declination) * std::sin(rotation);
        const float up = std::sin(latitude) * std::sin(declination)
            + std::cos(latitude) * std::cos(declination) * std::cos(rotation);
        const float north = std::cos(latitude) * std::sin(declination)
            - std::sin(latitude) * std::cos(declination) * std::cos(rotation);
        return { east, up, north, 0.0f };
    }

    XMFLOAT4 orientDirection(const XMFLOAT4& direction, float yaw)
    {
        XMFLOAT4 oriented;
        XMStoreFloat4(&oriented, XMVector4Transform(XMLoadFloat4(&direction), XMMatrixRotationY(yaw)));
        return oriented;
    }

    bool loadSkyTexture(ID3D11Device* device, const wchar_t* path, ID3D11ShaderResourceView** view)
    {
        DirectX::ScratchImage image;
        DirectX::TexMetadata metadata{};
        return SUCCEEDED(DirectX::LoadFromDDSFile(path, DirectX::DDS_FLAGS_NONE, &metadata, image))
            && SUCCEEDED(DirectX::CreateShaderResourceView(device, image.GetImages(), image.GetImageCount(), metadata, view));
    }
}

void SkyDome::Init()
{
    // The manager draws it at the far plane after opaque scenery.
    m_Layer = -1;
    ComPtr<ID3DBlob> vertex, pixel;
    if (FAILED(D3DReadFileToBlob(L"shader/SkyDomeVS.cso", vertex.GetAddressOf()))
        || FAILED(D3DReadFileToBlob(L"shader/SkyDomePS.cso", pixel.GetAddressOf()))) return;

    auto* gpu = Renderer::GetDevice();
    if (FAILED(gpu->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr, m_vertex.GetAddressOf()))
        || FAILED(gpu->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(), nullptr, m_pixel.GetAddressOf()))) return;

    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = sizeof(SkyFrame);
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    gpu->CreateBuffer(&desc, nullptr, m_frame.GetAddressOf());

    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
    sampler.MaxAnisotropy = 1;
    sampler.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    if (loadSkyTexture(gpu, L"asset/texture/SummerClouds.dds", m_cloudDensity.GetAddressOf()))
        gpu->CreateSamplerState(&sampler, m_cloudSampler.GetAddressOf());

    sampler.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    loadSkyTexture(gpu, L"asset/texture/SummerStars.dds", m_stars.GetAddressOf());
    loadSkyTexture(gpu, L"asset/texture/SummerMilkyWay.dds", m_milkyWay.GetAddressOf());
    if (m_stars || m_milkyWay)
        gpu->CreateSamplerState(&sampler, m_starSampler.GetAddressOf());
}

void SkyDome::Uninit()
{
    ID3D11Buffer* none = nullptr;
    ID3D11ShaderResourceView* noDensity = nullptr;
    ID3D11SamplerState* noSampler = nullptr;
    auto* context = Renderer::GetDeviceContext();
    context->PSSetConstantBuffers(skySlot, 1, &none);
    context->PSSetShaderResources(cloudDensitySlot, 1, &noDensity);
    context->PSSetSamplers(cloudSamplerSlot, 1, &noSampler);
    context->PSSetShaderResources(starAtlasSlot, 1, &noDensity);
    context->PSSetShaderResources(milkyWayAtlasSlot, 1, &noDensity);
    context->PSSetSamplers(starSamplerSlot, 1, &noSampler);
    m_cloudDensity.Reset();
    m_cloudSampler.Reset();
    m_stars.Reset();
    m_milkyWay.Reset();
    m_starSampler.Reset();
    m_flights.reset();
    m_frame.Reset();
    m_vertex.Reset();
    m_pixel.Reset();
    GameObject::Uninit();
}

void SkyDome::enableRuralFlights()
{
    if (m_flights) return;
    m_flights = std::make_unique<RuralSkyLife>();
    m_flights->init();
}

void SkyDome::advance(float seconds, bool editing)
{
    if (editing && !m_clock.runInEditor) return;
    seconds = std::clamp(seconds, 0.0f, 0.25f);
    m_clock.hour = std::fmod(m_clock.hour + seconds * 24.0f / (60.0f * m_clock.dayMinutes), 24.0f);
    m_clock.cloudSeconds += seconds;
    if (m_flights)
        m_flights->advance(seconds, celestialDirection(m_clock.hour, 22.5f * XM_PI / 180.0f).y > 0.025f);
}

DirectX::XMFLOAT4 SkyDome::sunDirection() const
{
    auto solar = celestialDirection(m_clock.hour, 22.5f * XM_PI / 180.0f);
    if (!m_clock.labSunDirection) return orientDirection(solar, m_clock.orientationYaw);
    // 日中は照明パネルで指定した方位と仰角を使う。朝夕は時刻の軌道へ滑らかに戻す。
    const float yaw = XMConvertToRadians(m_clock.lighting.yaw);
    const float pitch = XMConvertToRadians(m_clock.lighting.pitch);
    const XMVECTOR lab = XMVectorSet(std::sin(yaw) * std::cos(pitch), std::sin(pitch),
        std::cos(yaw) * std::cos(pitch), 0.0f);
    XMStoreFloat4(&solar, XMVector3Normalize(XMVectorLerp(XMLoadFloat4(&solar), lab, smooth(0.10f, 0.39f, solar.y))));
    return orientDirection(solar, m_clock.orientationYaw);
}

DirectX::XMFLOAT4 SkyDome::bindFrame() const
{
    if (!m_frame) return {};
    SkyFrame frame{};
    frame.sun = sunDirection();
    frame.moon = orientDirection(celestialDirection(m_clock.hour + 12.8f, 6.0f * XM_PI / 180.0f), m_clock.orientationYaw);
    const float sunHeight = celestialDirection(m_clock.hour, 22.5f * XM_PI / 180.0f).y;
    const float daylight = smooth(-0.19f, 0.28f, sunHeight);
    const float twilight = smooth(-0.22f, -0.035f, sunHeight) * (1.0f - smooth(-0.02f, 0.24f, sunHeight));
    frame.sun.w = smooth(-0.022f, 0.31f, sunHeight);
    // 太陽が高い時間ほど夏の直射光を強くする。担当:ozawa souma        日付:2026/11/29
    const float clearWeather = m_clock.clearSummerSky * smooth(0.18f, 0.53f, sunHeight);
    frame.summerLighting = { m_clock.summerSun * smooth(0.18f, 0.66f, sunHeight),
        m_clock.townAtmosphere * smooth(0.14f, 0.43f, sunHeight),
        m_clock.lighting.sunEnabled ? m_clock.lighting.sunPower * m_clock.summerSun * frame.sun.w
            / (3.9f + 1.60f * clearWeather) : 0.0f,
        clearWeather };
    frame.moon.w = smooth(-0.045f, 0.25f, frame.moon.y) * (1.0f - daylight);
    frame.cycle = { daylight, twilight, m_clock.cloudSeconds, 1.0f };
    // 標準の太陽方向に、起動直後から雲の切れ間が来るように配置する。
    const float windAngle = 0.40f + m_clock.cloudSeconds * 0.0034f;
    frame.cloudWind = { std::cos(windAngle), std::sin(windAngle),
        m_cloudDensity && m_cloudSampler ? 1.0f : 0.0f, 0.0f };
    const float sidereal = summerSiderealAngle + (m_clock.hour - 21.0f) * XM_PI / 12.0f;
    frame.sidereal = { std::cos(sidereal), std::sin(sidereal), std::sin(latitude), std::cos(latitude) };
    if (m_flights) m_flights->aircraftFrame(frame.aircraftRoute, frame.aircraftFlight, frame.aircraftShape);

    LIGHT light{};
    light.Enable = true;
    const auto& source = sunHeight > -0.025f ? frame.sun : frame.moon;
    light.Direction = { -source.x, -source.y, -source.z, 0.0f };
    light.Ambient = { 0.14f + daylight * 0.38f + twilight * 0.07f,
        0.18f + daylight * 0.38f + twilight * 0.027f, 0.26f + daylight * 0.33f, 1.0f };
    const float warmth = 1.0f - smooth(0.03f, 0.38f, sunHeight);
    const float moonlight = sunHeight > -0.025f ? 0.0f : frame.moon.w;
    light.Diffuse = { 0.79f * frame.sun.w + 0.09f * moonlight,
        (0.75f - 0.28f * warmth) * frame.sun.w + 0.12f * moonlight,
        (0.68f - 0.40f * warmth) * frame.sun.w + 0.20f * moonlight, 1.0f };
    Renderer::SetLight(light);

    auto* context = Renderer::GetDeviceContext();
    context->UpdateSubresource(m_frame.Get(), 0, nullptr, &frame, 0, 0);
    context->PSSetConstantBuffers(skySlot, 1, m_frame.GetAddressOf());
    context->PSSetShaderResources(cloudDensitySlot, 1, m_cloudDensity.GetAddressOf());
    context->PSSetSamplers(cloudSamplerSlot, 1, m_cloudSampler.GetAddressOf());
    context->PSSetShaderResources(milkyWayAtlasSlot, 1, m_milkyWay.GetAddressOf());
    context->PSSetSamplers(starSamplerSlot, 1, m_starSampler.GetAddressOf());
    return frame.sun;
}

void SkyDome::Draw()
{
    if (!m_frame) return;
    auto* context = Renderer::GetDeviceContext();
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(m_vertex.Get(), nullptr, 0);
    context->PSSetShader(m_pixel.Get(), nullptr, 0);
    context->PSSetShaderResources(starAtlasSlot, 1, m_stars.GetAddressOf());
    context->VSSetConstantBuffers(skySlot, 1, m_frame.GetAddressOf());
    context->VSSetShaderResources(cloudDensitySlot, 1, m_cloudDensity.GetAddressOf());
    context->VSSetSamplers(cloudSamplerSlot, 1, m_cloudSampler.GetAddressOf());
    context->Draw(3, 0);
    ID3D11Buffer* noFrame = nullptr;
    ID3D11ShaderResourceView* noClouds = nullptr;
    ID3D11SamplerState* noSampler = nullptr;
    context->VSSetConstantBuffers(skySlot, 1, &noFrame);
    context->VSSetShaderResources(cloudDensitySlot, 1, &noClouds);
    context->VSSetSamplers(cloudSamplerSlot, 1, &noSampler);
}

void SkyDome::drawBirds(FXMMATRIX view, CXMMATRIX projection) const
{
    if (!m_flights) return;
    const float sunHeight = celestialDirection(m_clock.hour, 22.5f * XM_PI / 180.0f).y;
    m_flights->drawBirds(view, projection, smooth(0.025f, 0.20f, sunHeight));
}

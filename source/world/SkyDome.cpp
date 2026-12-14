#include "framework/main.h"
#include "graphics/renderer.h"
#include "world/SkyDome.h"
#include "world/SummerConstellations.h"

#include <algorithm>
#include <cmath>
#include <d3dcompiler.h>
#include <random>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace
{
    constexpr UINT skySlot = 13;
    constexpr UINT cloudDensitySlot = 8;
    constexpr UINT cloudSamplerSlot = 4;
    constexpr UINT starAtlasSlot = 19;
    constexpr UINT milkyWayAtlasSlot = 20;
    constexpr UINT lunarAlbedoSlot = 21;
    constexpr UINT starSamplerSlot = 6;
    constexpr float latitude = 35.0f * XM_PI / 180.0f;
    // Local mean sidereal angle at 21:00 JST on 2026-08-15, at 139.7 degrees east.
    constexpr float summerSiderealAngle = 283.61f * XM_PI / 180.0f;
    constexpr float siderealRadiansPerHour = 1.0027379f * XM_PI / 12.0f;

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
        XMFLOAT4 orientation;
        XMFLOAT4 meteorStart;
        XMFLOAT4 meteorPath;
        XMFLOAT4 viewport;
    };

    struct ConstellationInstance
    {
        XMFLOAT4 from; // w selects a star marker instead of a line
        XMFLOAT3 to;
    };

    XMFLOAT3 equatorialDirection(XMFLOAT2 degrees)
    {
        const float rightAscension = XMConvertToRadians(degrees.x);
        const float declination = XMConvertToRadians(degrees.y);
        const float parallel = std::cos(declination);
        return { parallel * std::cos(rightAscension), std::sin(declination), parallel * std::sin(rightAscension) };
    }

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

    void setMeteor(float seconds, float daylight, SkyFrame& frame)
    {
        constexpr float interval = 20.0f;
        constexpr float twilightLimit = 0.085f;
        if (daylight >= twilightLimit) return;

        const float window = std::floor(seconds / interval);
        std::minstd_rand random((static_cast<unsigned int>(window) + 1u) * 0x5bf03635u);
        const auto range = [&](float low, float high) { return std::uniform_real_distribution<float>(low, high)(random); };
        const float age = seconds - window * interval - range(1.0f, 17.5f);
        const float lifetime = range(0.66f, 1.08f);
        if (age <= 0.0f || age >= lifetime) return;

        const float azimuth = range(0.0f, XM_2PI);
        const float height = range(0.33f, 0.78f);
        const float horizontal = std::sqrt(1.0f - height * height);
        const XMVECTOR start = XMVectorSet(std::sin(azimuth) * horizontal, height, std::cos(azimuth) * horizontal, 0.0f);
        const XMVECTOR right = XMVectorSet(std::cos(azimuth), 0.0f, -std::sin(azimuth), 0.0f);
        const XMVECTOR up = XMVector3Cross(start, right);
        const float side = range(0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f;
        const XMVECTOR forward = XMVector3Normalize(XMVectorSubtract(XMVectorScale(right, side),
            XMVectorScale(up, range(0.35f, 0.85f))));
        const float brightness = smooth(0.0f, 0.10f, age) * (1.0f - smooth(0.65f * lifetime, lifetime, age))
            * (1.0f - smooth(0.0f, twilightLimit, daylight));
        XMStoreFloat4(&frame.meteorStart, XMVectorSetW(start, brightness));
        XMStoreFloat4(&frame.meteorPath, XMVectorSetW(forward, age * range(0.16f, 0.29f)));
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
    loadSkyTexture(gpu, L"asset/texture/LunarAlbedo.dds", m_lunarAlbedo.GetAddressOf());
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    if (m_stars || m_milkyWay || m_lunarAlbedo)
        gpu->CreateSamplerState(&sampler, m_starSampler.GetAddressOf());

    initConstellations(gpu);
}

void SkyDome::initConstellations(ID3D11Device* device)
{
    ComPtr<ID3DBlob> vertex, pixel;
    if (FAILED(D3DReadFileToBlob(L"shader/SkyConstellationVS.cso", vertex.GetAddressOf()))
        || FAILED(D3DReadFileToBlob(L"shader/SkyConstellationPS.cso", pixel.GetAddressOf()))) return;
    if (FAILED(device->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr, m_constellationVertex.GetAddressOf()))
        || FAILED(device->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(), nullptr, m_constellationPixel.GetAddressOf()))) return;

    const D3D11_INPUT_ELEMENT_DESC input[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(ConstellationInstance, from), D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "POSITION", 1, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(ConstellationInstance, to), D3D11_INPUT_PER_INSTANCE_DATA, 1 },
    };
    if (FAILED(device->CreateInputLayout(input, _countof(input), vertex->GetBufferPointer(), vertex->GetBufferSize(),
        m_constellationLayout.GetAddressOf()))) return;

    constexpr size_t linkCount = _countof(SummerConstellations::links);
    std::vector<ConstellationInstance> instances;
    std::vector<XMFLOAT2> stars;
    instances.reserve(linkCount * 2);
    stars.reserve(linkCount * 2);
    for (const auto& link : SummerConstellations::links)
    {
        const auto direction = equatorialDirection(link.from);
        instances.push_back({ { direction.x, direction.y, direction.z, 0.0f }, equatorialDirection(link.to) });
        stars.push_back(link.from);
        stars.push_back(link.to);
    }

    // Place one marker per star, including stars shared by two figures.
    std::sort(stars.begin(), stars.end(), [](const XMFLOAT2& a, const XMFLOAT2& b) {
        return a.x == b.x ? a.y < b.y : a.x < b.x;
    });
    stars.erase(std::unique(stars.begin(), stars.end(), [](const XMFLOAT2& a, const XMFLOAT2& b) {
        return a.x == b.x && a.y == b.y;
    }), stars.end());
    for (const auto& star : stars)
    {
        const auto direction = equatorialDirection(star);
        instances.push_back({ { direction.x, direction.y, direction.z, 1.0f }, {} });
    }

    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = static_cast<UINT>(instances.size() * sizeof(ConstellationInstance));
    buffer.Usage = D3D11_USAGE_IMMUTABLE;
    buffer.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    const D3D11_SUBRESOURCE_DATA data{ instances.data() };
    if (SUCCEEDED(device->CreateBuffer(&buffer, &data, m_constellationGeometry.GetAddressOf())))
        m_constellationInstanceCount = static_cast<UINT>(instances.size());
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
    context->PSSetShaderResources(lunarAlbedoSlot, 1, &noDensity);
    context->PSSetSamplers(starSamplerSlot, 1, &noSampler);
    m_cloudDensity.Reset();
    m_cloudSampler.Reset();
    m_stars.Reset();
    m_milkyWay.Reset();
    m_lunarAlbedo.Reset();
    m_starSampler.Reset();
    m_constellationGeometry.Reset();
    m_constellationInstanceCount = 0;
    m_constellationLayout.Reset();
    m_constellationVertex.Reset();
    m_constellationPixel.Reset();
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
        m_cloudDensity && m_cloudSampler ? 1.0f : 0.0f, m_clock.fieldSunset };
    // Repeat the same summer night. Wrap the reference during daylight to keep midnight continuous.
    const float hoursFromReference = std::remainder(m_clock.hour - 21.0f, 24.0f);
    const float sidereal = summerSiderealAngle + hoursFromReference * siderealRadiansPerHour;
    frame.sidereal = { std::cos(sidereal), std::sin(sidereal), std::sin(latitude), std::cos(latitude) };
    frame.orientation = { std::cos(m_clock.orientationYaw), std::sin(m_clock.orientationYaw),
        m_lunarAlbedo && m_starSampler ? 1.0f : 0.0f, m_clock.photographicDaySky ? 1.0f : 0.0f };
    setMeteor(m_clock.cloudSeconds, daylight, frame);
    frame.viewport = { 1.0f / renderWidth(), 1.0f / renderHeight(), m_clock.sunsetBloom, m_clock.sunsetSpread };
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
    context->PSSetShaderResources(lunarAlbedoSlot, 1, m_lunarAlbedo.GetAddressOf());
    context->VSSetConstantBuffers(skySlot, 1, m_frame.GetAddressOf());
    context->VSSetShaderResources(cloudDensitySlot, 1, m_cloudDensity.GetAddressOf());
    context->VSSetSamplers(cloudSamplerSlot, 1, m_cloudSampler.GetAddressOf());
    context->Draw(3, 0);
    if (m_clock.showConstellations && m_constellationGeometry)
        drawConstellations(context);
    ID3D11Buffer* noFrame = nullptr;
    ID3D11ShaderResourceView* noClouds = nullptr;
    ID3D11SamplerState* noSampler = nullptr;
    context->VSSetConstantBuffers(skySlot, 1, &noFrame);
    context->VSSetShaderResources(cloudDensitySlot, 1, &noClouds);
    context->VSSetSamplers(cloudSamplerSlot, 1, &noSampler);
}

void SkyDome::drawConstellations(ID3D11DeviceContext* context) const
{
    ComPtr<ID3D11BlendState> previousBlend;
    float blendFactor[4]{};
    UINT sampleMask = 0;
    context->OMGetBlendState(previousBlend.GetAddressOf(), blendFactor, &sampleMask);
    Renderer::SetAddBlendEnable(false);
    context->IASetInputLayout(m_constellationLayout.Get());
    const UINT stride = sizeof(ConstellationInstance), offset = 0;
    context->IASetVertexBuffers(0, 1, m_constellationGeometry.GetAddressOf(), &stride, &offset);
    context->VSSetShader(m_constellationVertex.Get(), nullptr, 0);
    context->PSSetShader(m_constellationPixel.Get(), nullptr, 0);
    context->DrawInstanced(6, m_constellationInstanceCount, 0, 0);
    ID3D11Buffer* noBuffer = nullptr;
    context->IASetVertexBuffers(0, 1, &noBuffer, &stride, &offset);
    context->IASetInputLayout(nullptr);
    context->OMSetBlendState(previousBlend.Get(), blendFactor, sampleMask);
}

void SkyDome::drawBirds(FXMMATRIX view, CXMMATRIX projection) const
{
    if (!m_flights) return;
    const float sunHeight = celestialDirection(m_clock.hour, 22.5f * XM_PI / 180.0f).y;
    m_flights->drawBirds(view, projection, smooth(0.025f, 0.20f, sunHeight));
}

#include "framework/main.h"
#include "graphics/renderer.h"
#include "world/SkyDome.h"
#include "world/RuralSolar.h"
#include "world/RuralCelestial.h"
#include "world/SummerConstellations.h"
#include "editor/SceneEditor.h"

#include <algorithm>
#include <cmath>
#include <cstring>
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
    constexpr float latitude = RuralSolar::latitude;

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
        XMFLOAT4 weather;
        XMFLOAT4 weatherWind;
        XMFLOAT4 weatherMotion;
        XMFLOAT4 lightning;
        XMFLOAT4 weatherClouds;
        XMFLOAT4 cloudClimate;
        XMFLOAT4 cloudTracks;
        XMFLOAT4 cloudCells[RuralWeather::cloudCellCount];
        XMFLOAT4 solarAtmosphere;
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
        const auto direction = RuralSolar::direction(hour, declination);
        return { direction.x, direction.y, direction.z, 0.0f };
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
    m_rainSound.reset();
    m_thunderSound.reset();
    m_weather.reset();
    m_rainVertex.Reset();
    m_rainPixel.Reset();
    m_rainDepth.Reset();
    m_rainRasterizer.Reset();
    m_splashVertex.Reset();
    m_splashLayout.Reset();
    m_splashInstances.Reset();
    m_dripVertex.Reset();
    m_rainImpacts.clear();
    m_rainDrips.clear();
    m_dripAnchors.clear();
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

void SkyDome::enableWeather()
{
    if (m_weather) return;
    m_weather = std::make_unique<RuralWeather>();
    m_weather->initializeClouds(m_clock.hour);

    const auto loadSound = [](const char* path) -> std::unique_ptr<Audio> {
        auto sound = std::make_unique<Audio>(nullptr);
        if (!sound->Load(path)) return {};
        return sound;
    };
    m_rainSound = loadSound("asset/Audio/rural-town/weather-rain.wav");
    m_thunderSound = loadSound("asset/Audio/rural-town/weather-thunder.wav");

    ComPtr<ID3DBlob> vertex, pixel;
    if (FAILED(D3DReadFileToBlob(L"shader/RuralRainVS.cso", vertex.GetAddressOf()))
        || FAILED(D3DReadFileToBlob(L"shader/RuralRainPS.cso", pixel.GetAddressOf()))) return;
    auto* device = Renderer::GetDevice();
    if (FAILED(device->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr, m_rainVertex.GetAddressOf()))
        || FAILED(device->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(), nullptr, m_rainPixel.GetAddressOf()))) return;
    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthEnable = TRUE;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    if (FAILED(device->CreateDepthStencilState(&depth, m_rainDepth.GetAddressOf()))) return;
    D3D11_RASTERIZER_DESC rasterizer{};
    rasterizer.FillMode = D3D11_FILL_SOLID;
    rasterizer.CullMode = D3D11_CULL_NONE;
    rasterizer.DepthClipEnable = TRUE;
    if (FAILED(device->CreateRasterizerState(&rasterizer, m_rainRasterizer.GetAddressOf()))) return;

    ComPtr<ID3DBlob> splash;
    if (FAILED(D3DReadFileToBlob(L"shader/RuralSplashVS.cso", splash.GetAddressOf()))) return;
    const D3D11_INPUT_ELEMENT_DESC input[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(RainImpact, hit), D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "POSITION", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(RainImpact, appearance), D3D11_INPUT_PER_INSTANCE_DATA, 1 },
    };
    if (FAILED(device->CreateVertexShader(splash->GetBufferPointer(), splash->GetBufferSize(), nullptr, m_splashVertex.GetAddressOf()))
        || FAILED(device->CreateInputLayout(input, _countof(input), splash->GetBufferPointer(), splash->GetBufferSize(),
            m_splashLayout.GetAddressOf()))) return;
    D3D11_BUFFER_DESC instances{};
    instances.ByteWidth = maxRainImpacts * sizeof(RainImpact);
    instances.Usage = D3D11_USAGE_DYNAMIC;
    instances.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    instances.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device->CreateBuffer(&instances, nullptr, m_splashInstances.GetAddressOf()))) return;
    m_rainImpacts.reserve(maxRainImpacts);
    m_rainDrips.reserve(112);
    m_dripAnchors.reserve(112);
    ComPtr<ID3DBlob> drip;
    if (SUCCEEDED(D3DReadFileToBlob(L"shader/RuralDripVS.cso", drip.GetAddressOf())))
        device->CreateVertexShader(drip->GetBufferPointer(), drip->GetBufferSize(), nullptr, m_dripVertex.GetAddressOf());
}

void SkyDome::advance(float seconds, bool editing)
{
    seconds = std::clamp(seconds, 0.0f, 0.25f);
    const bool runClock = !editing || m_clock.runInEditor;
    const float elapsedHours = runClock ? seconds * 24.0f / (60.0f * m_clock.dayMinutes) : 0.0f;
    m_clock.hour = std::fmod(m_clock.hour + elapsedHours, 24.0f);
    if (m_weather)
        m_thunderDue |= m_weather->advance(seconds, runClock, m_clock.hour, elapsedHours);
    if (!runClock) return;
    m_clock.cloudSeconds += seconds;
    if (m_flights)
        m_flights->advance(seconds, celestialDirection(m_clock.hour, RuralSolar::declination).y > 0.025f
            && !raining());
}

void SkyDome::skipToHour(float hour)
{
    // The bench advances to the next occurrence of the chosen time. Simulate the
    // intervening weather in small clock increments, rather than spawning a new sky.
    hour = std::fmod(hour + 24.0f, 24.0f);
    float remaining = std::fmod(hour - m_clock.hour + 24.0f, 24.0f);
    if (m_weather)
    {
        while (remaining > 0.00001f)
        {
            const float step = std::min(remaining, 0.05f);
            const float seconds = step * (60.0f * m_clock.dayMinutes) / 24.0f;
            m_clock.hour = std::fmod(m_clock.hour + step, 24.0f);
            m_weather->advance(seconds, true, m_clock.hour, step);
            m_clock.cloudSeconds += seconds;
            remaining -= step;
        }
        m_thunderDue = false;
    }
    m_clock.hour = hour;
}

LabLightSettings SkyDome::weatherLighting() const
{
    auto light = m_clock.lighting;
    if (!m_weather) return light;
    const auto& weather = m_weather->frame();
    const auto solar = RuralSolar::atmosphere(m_clock.hour, RuralSolar::direction(m_clock.hour).y);
    // Change only the per-frame lighting copy; editor-authored midday values
    // and the title scene remain untouched.
    const float gold = solar.golden * (1.0f - 0.88f * weather.cover);
    light.sun[1] *= 1.0f - gold * (0.29f - 0.08f * solar.dawn);
    light.sun[2] *= 1.0f - gold * (0.64f - 0.17f * solar.dawn);
    const float twilight = solar.twilight * (1.0f - weather.cover);
    light.fog[0] += (0.44f - light.fog[0]) * twilight * 0.72f;
    light.fog[1] += (0.33f - light.fog[1]) * twilight * 0.48f;
    light.fog[2] += (0.39f - light.fog[2]) * twilight * 0.38f;
    light.exposure += 0.12f * twilight;
    light.sunPower *= 1.0f - 0.73f * weather.cover;
    const float rainCloud = smooth(0.04f, 0.68f, weather.rain);
    light.ambient[0] += (0.63f - light.ambient[0]) * rainCloud;
    light.ambient[1] += (0.67f - light.ambient[1]) * rainCloud;
    light.ambient[2] += (0.72f - light.ambient[2]) * rainCloud;
    light.shadowStrength *= (1.0f - 0.82f * weather.cover) * smooth(0.06f, 0.16f, RuralSolar::direction(m_clock.hour).y);
    light.groveStrength *= 1.0f - weather.cover;
    light.ambientPower = light.ambientPower * (1.0f + 0.32f * weather.cover) + 0.44f * weather.flash;
    light.exposure += 0.68f * weather.flash - 0.19f * weather.rain;
    light.saturation *= 1.0f - 0.15f * weather.cover;
    return light;
}

DirectX::XMFLOAT4 SkyDome::sunDirection() const
{
    auto solar = celestialDirection(m_clock.hour, RuralSolar::declination);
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
    const auto moon = RuralCelestial::moonDirection(m_clock.hour);
    frame.moon = orientDirection({moon.x, moon.y, moon.z, 0.0f}, m_clock.orientationYaw);
    const float sunHeight = celestialDirection(m_clock.hour, RuralSolar::declination).y;
    const float daylight = smooth(-0.19f, 0.28f, sunHeight);
    const float twilight = smooth(-0.22f, -0.035f, sunHeight) * (1.0f - smooth(-0.02f, 0.24f, sunHeight));
    const auto solar = RuralSolar::atmosphere(m_clock.hour, sunHeight);
    if (m_weather)
        frame.solarAtmosphere = {solar.dawn, solar.golden, solar.twilight, solar.direct};
    frame.sun.w = m_weather ? solar.direct : smooth(-0.022f, 0.31f, sunHeight);
    const auto weather = m_weather ? m_weather->frame() : RuralWeather::Frame{};
    if (m_weather)
    {
        frame.weather = {weather.cover, weather.rain, weather.storm, weather.flash};
        frame.weatherWind = {weather.windX, weather.windZ, weather.driftX, weather.driftZ};
        frame.weatherMotion = {weather.seconds, 1.0f, weather.wetness, weather.puddles};
        frame.lightning = {weather.lightningX, weather.lightningZ, weather.lightningShape, 0.0f};
        frame.weatherClouds = {weather.lowDriftX, weather.lowDriftZ, weather.cloudWind, 0.0f};
        frame.cloudClimate = {weather.humidity, weather.convection, weather.highCloud, weather.lowCloud};
        frame.cloudTracks = {weather.cloudDriftX, weather.cloudDriftZ, weather.highDriftX, weather.highDriftZ};
        for (std::size_t i = 0; i < RuralWeather::cloudCellCount; ++i)
        {
            const auto& cloud = weather.clouds[i];
            frame.cloudCells[i] = {cloud.width, cloud.height, cloud.density, cloud.development};
        }
    }
    // 太陽が高い時間ほど夏の直射光を強くする。担当:ozawa souma        日付:2026/11/29
    const float clearWeather = m_clock.clearSummerSky * smooth(0.18f, 0.53f, sunHeight) * (1.0f - weather.cover);
    frame.summerLighting = { m_clock.summerSun * smooth(0.18f, 0.66f, sunHeight),
        m_clock.townAtmosphere * smooth(0.14f, 0.43f, sunHeight),
        m_clock.lighting.sunEnabled ? m_clock.lighting.sunPower * m_clock.summerSun * frame.sun.w
            * (1.0f - 0.94f * weather.cover) / (3.9f + 1.60f * clearWeather) : 0.0f,
        clearWeather };
    frame.moon.w = smooth(-0.045f, 0.25f, frame.moon.y) * (1.0f - daylight);
    frame.cycle = { daylight, m_weather ? solar.twilight : twilight, m_clock.cloudSeconds, 1.0f };
    // 標準の太陽方向に、起動直後から雲の切れ間が来るように配置する。
    const float windAngle = 0.40f + (m_weather ? 0.0f : m_clock.cloudSeconds * 0.0034f);
    frame.cloudWind = { std::cos(windAngle), std::sin(windAngle),
        m_cloudDensity && m_cloudSampler ? 1.0f : 0.0f, m_clock.fieldSunset };
    const float sidereal = RuralCelestial::siderealAngle(m_clock.hour);
    frame.sidereal = { std::cos(sidereal), std::sin(sidereal), std::sin(latitude), std::cos(latitude) };
    frame.orientation = { std::cos(m_clock.orientationYaw), std::sin(m_clock.orientationYaw),
        m_lunarAlbedo && m_starSampler ? 1.0f : 0.0f, m_clock.photographicDaySky ? 1.0f : 0.0f };
    setMeteor(m_clock.cloudSeconds, daylight, frame);
    frame.viewport = { 1.0f / renderWidth(), 1.0f / renderHeight(), m_clock.sunsetBloom, m_clock.sunsetSpread };
    if (m_flights && !raining()) m_flights->aircraftFrame(frame.aircraftRoute, frame.aircraftFlight, frame.aircraftShape);

    LIGHT light{};
    light.Enable = true;
    const auto& source = sunHeight > -0.025f ? frame.sun : frame.moon;
    light.Direction = { -source.x, -source.y, -source.z, 0.0f };
    light.Ambient = { 0.14f + daylight * 0.38f + twilight * 0.07f,
        0.18f + daylight * 0.38f + twilight * 0.027f, 0.26f + daylight * 0.33f, 1.0f };
    light.Ambient.x += 0.22f * weather.flash;
    light.Ambient.y += 0.27f * weather.flash;
    light.Ambient.z += 0.34f * weather.flash;
    const float warmth = m_weather ? solar.golden : 1.0f - smooth(0.03f, 0.38f, sunHeight);
    const float moonlight = sunHeight > -0.025f ? 0.0f : frame.moon.w;
    const float sunlight = frame.sun.w * (1.0f - 0.78f * weather.cover);
    light.Diffuse = { 0.79f * sunlight + 0.09f * moonlight,
        (0.75f - 0.28f * warmth) * sunlight + 0.12f * moonlight,
        (0.68f - 0.40f * warmth) * sunlight + 0.20f * moonlight, 1.0f };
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
    if (!m_flights || raining()) return;
    const float sunHeight = celestialDirection(m_clock.hour, RuralSolar::declination).y;
    m_flights->drawBirds(view, projection, smooth(0.025f, 0.20f, sunHeight));
}

void SkyDome::updateRainImpacts(const Vector3& eye)
{
    const auto& weather = m_weather->frame();
    const float now = weather.seconds;
    if (now < m_lastRainImpactTime) m_rainImpacts.clear();
    const float elapsed = std::clamp(now - m_lastRainImpactTime, 0.0f, 0.25f);
    m_lastRainImpactTime = now;
    m_rainImpacts.erase(std::remove_if(m_rainImpacts.begin(), m_rainImpacts.end(), [&](const RainImpact& hit) {
        return now - hit.hit.w >= hit.appearance.x;
    }), m_rainImpacts.end());

    m_impactCarry += elapsed * weather.rain * 830.0f;
    const auto count = static_cast<unsigned int>(m_impactCarry);
    m_impactCarry -= static_cast<float>(count);
    const auto range = [&](float low, float high) { return std::uniform_real_distribution<float>(low, high)(m_splashRandom); };
    for (unsigned int i = 0; i < count && m_rainImpacts.size() < maxRainImpacts; ++i)
    {
        const float angle = range(0.0f, XM_2PI);
        const float radius = 12.0f * std::sqrt(range(0.0f, 1.0f));
        const float x = eye.x + radius * std::cos(angle);
        const float z = eye.z + radius * std::sin(angle);
        float height = 0.0f;
        bool onWater = false;
        if (!SceneEditor::rainImpactSurface(x, z, height, onWater)) continue;
        const float lifetime = onWater ? range(0.16f, 0.33f) : range(0.11f, 0.24f);
        const float size = (onWater ? 1.16f : 1.0f) * range(0.050f, 0.117f);
        const float born = now - elapsed * static_cast<float>(i) / static_cast<float>(count);
        m_rainImpacts.push_back({{x, height + 0.012f, z, born}, {lifetime, range(0.0f, XM_2PI), size, onWater ? 1.0f : 0.0f}});
    }
}

void SkyDome::updateRainDrips(const Vector3& eye)
{
    const float now = m_weather->frame().seconds;
    const float dx = eye.x - m_dripEye.x, dz = eye.z - m_dripEye.z;
    if (now >= m_dripsSampleTime && now - m_dripsSampleTime < 0.85f && dx * dx + dz * dz < 9.0f) return;
    m_dripsSampleTime = now;
    m_dripEye = eye;
    m_rainDrips.clear();
    SceneEditor::rainDripAnchors(eye, m_dripAnchors);
    for (const auto& anchor : m_dripAnchors)
    {
        float ground = 0.0f;
        bool onWater = false;
        if (!SceneEditor::rainImpactSurface(anchor.x, anchor.z, ground, onWater) || anchor.y < ground + 0.36f) continue;
        const float sequence = std::sin(anchor.x * 12.9898f + anchor.y * 4.179f + anchor.z * 78.233f) * 153.593f;
        const float jitter = sequence - std::floor(sequence);
        const float leaf = anchor.w;
        const float spacing = (leaf > 0.5f ? 1.27f : 0.53f) + jitter * 1.07f;
        const float radius = (leaf > 0.5f ? 0.015f : 0.019f) + jitter * 0.012f;
        m_rainDrips.push_back({{anchor.x, anchor.y, anchor.z, jitter * 9.37f}, {ground, spacing, radius, leaf}});
    }
}

void SkyDome::drawRain(const Vector3& eye)
{
    if (!m_frame || !m_weather || !m_rainVertex || !m_rainPixel || !m_rainDepth || !m_rainRasterizer) return;
    const float rain = m_weather->frame().rain;
    if (raining())
    {
        if (m_splashInstances) updateRainImpacts(eye);
    }
    else
    {
        m_rainImpacts.clear();
        m_lastRainImpactTime = m_weather->frame().seconds;
        m_impactCarry = 0.0f;
    }

    if (m_dripVertex && m_splashInstances && m_weather->frame().wetness > 0.19f)
        updateRainDrips(eye);
    else
    {
        m_rainDrips.clear();
        m_dripsSampleTime = -1.0f;
    }
    if (!raining() && m_rainDrips.empty()) return;

    auto* context = Renderer::GetDeviceContext();
    ComPtr<ID3D11BlendState> previousBlend;
    ComPtr<ID3D11DepthStencilState> previousDepth;
    ComPtr<ID3D11RasterizerState> previousRasterizer;
    ComPtr<ID3D11Buffer> previousWeather;
    float blendFactor[4]{};
    UINT sampleMask = 0, stencilReference = 0;
    context->OMGetBlendState(previousBlend.GetAddressOf(), blendFactor, &sampleMask);
    context->OMGetDepthStencilState(previousDepth.GetAddressOf(), &stencilReference);
    context->RSGetState(previousRasterizer.GetAddressOf());
    context->VSGetConstantBuffers(skySlot, 1, previousWeather.GetAddressOf());

    context->OMSetDepthStencilState(m_rainDepth.Get(), 0);
    context->RSSetState(m_rainRasterizer.Get());
    Renderer::SetAddBlendEnable(false);
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetConstantBuffers(skySlot, 1, m_frame.GetAddressOf());
    context->VSSetShader(m_rainVertex.Get(), nullptr, 0);
    context->PSSetShader(m_rainPixel.Get(), nullptr, 0);
    if (raining()) context->DrawInstanced(6, static_cast<UINT>(4200.0f * rain), 0, 0);

    const auto drawWaterParticles = [&](const std::vector<RainImpact>& particles, ID3D11VertexShader* shader, UINT verticesPerParticle)
    {
        if (particles.empty()) return;
        D3D11_MAPPED_SUBRESOURCE mapping{};
        if (SUCCEEDED(context->Map(m_splashInstances.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapping)))
        {
            std::memcpy(mapping.pData, particles.data(), particles.size() * sizeof(RainImpact));
            context->Unmap(m_splashInstances.Get(), 0);
            constexpr UINT stride = sizeof(RainImpact), offset = 0;
            context->IASetInputLayout(m_splashLayout.Get());
            context->IASetVertexBuffers(0, 1, m_splashInstances.GetAddressOf(), &stride, &offset);
            context->VSSetShader(shader, nullptr, 0);
            context->DrawInstanced(verticesPerParticle, static_cast<UINT>(particles.size()), 0, 0);
            ID3D11Buffer* none = nullptr;
            context->IASetVertexBuffers(0, 1, &none, &stride, &offset);
        }
    };
    drawWaterParticles(m_rainImpacts, m_splashVertex.Get(), 18);
    drawWaterParticles(m_rainDrips, m_dripVertex.Get(), 6);

    context->VSSetConstantBuffers(skySlot, 1, previousWeather.GetAddressOf());
    context->RSSetState(previousRasterizer.Get());
    context->OMSetDepthStencilState(previousDepth.Get(), stencilReference);
    context->OMSetBlendState(previousBlend.Get(), blendFactor, sampleMask);
}

void SkyDome::updateWeatherAudio(bool muted)
{
    if (!m_weather) return;
    const float rain = m_weather->frame().rain;
    if (m_rainSound)
    {
        const float gain = muted ? 0.0f : rain * 0.46f;
        if (gain > 0.008f)
        {
            m_rainSound->SetVolume(gain);
            if (!m_rainSound->Playing()) m_rainSound->Play(true);
        }
        else if (m_rainSound->Playing()) m_rainSound->Stop();
    }
    if (m_thunderSound)
    {
        if (muted && m_thunderSound->Playing()) m_thunderSound->Stop();
        if (!muted && m_thunderDue)
        {
            m_thunderSound->SetVolume(0.55f);
            m_thunderSound->Play();
        }
    }
    m_thunderDue = false;
}

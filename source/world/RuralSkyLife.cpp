#include "framework/main.h"
#include "world/RuralSkyLife.h"
#include "graphics/renderer.h"

#include <DirectXCollision.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
    constexpr int maxFlockSize = 7;
    constexpr UINT birdVertexCapacity = 1200;
    constexpr float aircraftFadeSeconds = 4.0f;

    float smooth(float low, float high, float value)
    {
        const float t = std::clamp((value - low) / (high - low), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    void appendBird(std::vector<VERTEX_3D>& vertices, FXMMATRIX transform, bool kite, float flap,
        float plumage, float opacity)
    {
        const auto triangle = [&](XMFLOAT3 a, XMFLOAT3 b, XMFLOAT3 c, XMFLOAT3 color)
        {
            for (const auto& p : { a, b, c, a, c, b })
            {
                VERTEX_3D vertex{};
                XMStoreFloat3(&vertex.Position, XMVector3TransformCoord(XMLoadFloat3(&p), transform));
                vertex.Diffuse = { color.x * plumage, color.y * plumage, color.z * plumage, opacity };
                vertices.push_back(vertex);
            }
        };

        const XMFLOAT3 body = kite ? XMFLOAT3(0.24f, 0.17f, 0.12f) : XMFLOAT3(0.26f, 0.24f, 0.22f);
        const XMFLOAT3 feather = kite ? XMFLOAT3(0.15f, 0.102f, 0.079f) : XMFLOAT3(0.19f, 0.18f, 0.17f);
        const XMFLOAT3 primary = kite ? XMFLOAT3(0.095f, 0.077f, 0.062f) : feather;
        const XMFLOAT3 patch = kite ? XMFLOAT3(0.42f, 0.34f, 0.25f) : body;
        const XMFLOAT3 beak{ 0.32f, 0.25f, 0.16f };
        const XMFLOAT3 head{ 0, 0.014f, 0.32f }, rump{ 0, 0.005f, -0.27f };
        const XMFLOAT3 crown{ 0, 0.11f, 0.028f }, breast{ 0, -0.10f, 0.055f };
        for (float side : { -1.0f, 1.0f })
        {
            const XMFLOAT3 flank{ side * 0.108f, 0, -0.037f };
            triangle(head, crown, flank, body);
            triangle(head, flank, breast, body);
            triangle(rump, flank, crown, feather);
            triangle(rump, breast, flank, feather);
            triangle({ 0, 0.001f, 0.388f }, head, { side * 0.047f, -0.02f, 0.271f }, beak);
            const float tail = kite ? -0.60f : -0.47f;
            triangle({ 0, 0.008f, -0.15f }, { side * (kite ? 0.23f : 0.135f), -0.035f, tail },
                { 0, -0.024f, tail + (kite ? 0.16f : 0.022f) }, body);

            const float shoulder = flap + 0.07f * side;
            const float wrist = shoulder * 0.60f + 0.17f;
            const auto wing = [&](float x, float z)
            {
                const float inner = std::min(x, 0.55f), outer = x - inner;
                return XMFLOAT3(side * (inner * std::cos(shoulder) + outer * std::cos(wrist)),
                    0.019f + inner * std::sin(shoulder) + outer * std::sin(wrist), z);
            };
            const auto root = wing(0.067f, 0.115f), trailingRoot = wing(0.09f, -0.21f);
            const auto elbow = wing(0.50f, kite ? 0.169f : 0.093f);
            const auto trailingElbow = wing(0.50f, kite ? -0.23f : -0.13f);
            const auto outerWing = wing(0.78f, kite ? 0.095f : -0.01f);
            const auto hand = wing(0.66f, -0.135f);
            triangle(root, elbow, trailingRoot, body);
            triangle(elbow, trailingElbow, trailingRoot, feather);
            triangle(elbow, outerWing, hand, patch);
            triangle(elbow, hand, trailingElbow, feather);
            if (kite)
            {
                triangle(outerWing, wing(1.0f, 0.075f), hand, primary);
                triangle(outerWing, wing(0.99f, -0.011f), wing(0.69f, -0.188f), primary);
                triangle(hand, wing(0.95f, -0.096f), wing(0.62f, -0.212f), primary);
                triangle(hand, wing(0.86f, -0.186f), trailingElbow, primary);
            }
            else
            {
                triangle(outerWing, wing(1.0f, -0.10f), hand, primary);
                triangle(hand, wing(1.0f, -0.10f), trailingElbow, feather);
            }
        }
    }
}

void RuralSkyLife::init()
{
    m_random.seed(std::random_device{}());
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = birdVertexCapacity * sizeof(VERTEX_3D);
    desc.Usage = D3D11_USAGE_DYNAMIC;
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(Renderer::GetDevice()->CreateBuffer(&desc, nullptr, m_vertices.GetAddressOf()))) return;
    Renderer::CreateVertexShader(m_vertex.GetAddressOf(), m_layout.GetAddressOf(), "shader/unlitTextureVS.cso");
    Renderer::CreatePixelShader(m_pixel.GetAddressOf(), "shader/unlitTexturePS.cso");
}

bool RuralSkyLife::Schedule::ready(float seconds)
{
    if (active())
    {
        age += seconds;
        return false;
    }
    wait -= seconds;
    return wait <= 0.0f;
}

float RuralSkyLife::range(float low, float high)
{
    return std::uniform_real_distribution<float>(low, high)(m_random);
}

void RuralSkyLife::scheduleMorning()
{
    m_flock = { range(2.0f, 8.0f) };
    m_kite = { range(5.0f, 16.0f) };
    m_aircraft = { range(8.0f, 23.0f) };
}

void RuralSkyLife::startFlock()
{
    m_flock = { range(11.0f, 36.0f), 0.0f, range(15.0f, 22.0f) };
    m_flockCount = std::uniform_int_distribution<int>(3, maxFlockSize)(m_random);
    m_flockCenter = { range(-46.0f, 28.0f), range(-27.0f, 53.0f) };
    m_flockHeading = range(-XM_PI, XM_PI);
    m_flockHeight = range(15.0f, 26.0f);
    m_flockSize = range(0.23f, 0.34f);
}

void RuralSkyLife::startKite()
{
    m_kite = { range(17.0f, 51.0f), 0.0f, range(43.0f, 69.0f) };
    m_kiteCenter = { range(-42.0f, 50.0f), range(-43.0f, 44.0f) };
    m_kitePhase = range(-XM_PI, XM_PI);
    m_kiteRadius = range(40.0f, 67.0f);
    m_kiteHeight = range(49.0f, 88.0f);
    m_kiteTurn = range(0.155f, 0.235f) * (range(0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f);
}

void RuralSkyLife::startAircraft()
{
    const float heading = range(0.0f, XM_2PI);
    m_aircraftHeading = { std::cos(heading), std::sin(heading) };
    m_aircraftHeight = range(4850.0f, 6650.0f);
    m_aircraftSpeed = range(185.0f, 250.0f);
    m_aircraftStart = range(-8500.0f, -4750.0f);
    m_aircraftOffset = range(-5600.0f, 5600.0f);
    m_aircraftSize = range(58.0f, 77.0f);
    m_trailLife = range(34.0f, 62.0f);
    const float flightSeconds = (range(8600.0f, 11500.0f) - m_aircraftStart) / m_aircraftSpeed;
    m_aircraft = { range(28.0f, 75.0f), 0.0f, flightSeconds + m_trailLife };
}

void RuralSkyLife::advance(float seconds, bool daytime)
{
    if (daytime && !m_daytime) scheduleMorning();
    m_daytime = daytime;
    if (!daytime || seconds <= 0.0f) return;
    if (m_flock.ready(seconds)) startFlock();
    if (m_kite.ready(seconds)) startKite();
    if (m_aircraft.ready(seconds)) startAircraft();
}

void RuralSkyLife::aircraftFrame(XMFLOAT4& route, XMFLOAT4& flight, XMFLOAT4& shape) const
{
    if (!m_daytime || !m_aircraft.active()) return;
    const float passage = m_aircraft.duration - m_trailLife;
    const float along = m_aircraftStart + m_aircraftSpeed * m_aircraft.age;
    const float visible = smooth(0.0f, aircraftFadeSeconds, m_aircraft.age)
        * (1.0f - smooth(passage - aircraftFadeSeconds, passage, m_aircraft.age));
    route = { m_aircraftHeading.x, m_aircraftHeading.y, m_aircraftHeight, m_aircraftOffset };
    flight = { along, m_aircraftSpeed, m_aircraft.age, m_trailLife };
    shape = { m_aircraftSize, visible, passage, 0.0f };
}

void RuralSkyLife::drawBirds(FXMMATRIX view, CXMMATRIX projection, float daylight) const
{
    if (!m_daytime || daylight <= 0 || (!m_flock.active() && !m_kite.active())) return;
    if (!m_vertices || !m_layout || !m_vertex || !m_pixel) return;
    BoundingFrustum frustum;
    BoundingFrustum::CreateFromMatrix(frustum, projection);
    std::vector<VERTEX_3D> vertices;
    const auto bird = [&](const XMFLOAT3& center, float size, float yaw, float roll, float flap,
        bool kite, float tint, float visibility)
    {
        if (visibility < 0.01f) return;
        XMFLOAT3 inView;
        XMStoreFloat3(&inView, XMVector3TransformCoord(XMLoadFloat3(&center), view));
        if (!frustum.Intersects(BoundingSphere(inView, size * 1.12f))) return;
        if (vertices.capacity() == 0) vertices.reserve(birdVertexCapacity);
        const auto transform = XMMatrixScaling(size, size, size)
            * XMMatrixRotationRollPitchYaw(0.0f, yaw, roll) * XMMatrixTranslation(center.x, center.y, center.z);
        appendBird(vertices, transform, kite, flap, tint, visibility * daylight);
    };

    if (m_flock.active())
    {
        const float dx = std::sin(m_flockHeading), dz = std::cos(m_flockHeading);
        for (int i = 0; i < m_flockCount; ++i)
        {
            const float age = m_flock.age - i * 0.32f;
            const float progress = std::clamp(age / (m_flock.duration - 2.25f), 0.0f, 1.0f);
            const float distance = (progress - 0.5f) * 262.0f;
            const float phase = age * 2.2f + i * 1.79f;
            const float sway = ((i % 2) ? -1.0f : 1.0f) * ((i + 1) / 2) * 2.7f + 0.75f * std::sin(phase);
            const float y = m_flockHeight + 16.0f * (1.0f - std::sin(progress * XM_PI))
                + 1.0f * std::sin(phase) + 0.56f * (i % 3);
            const float opacity = smooth(0.0f, 0.12f, progress) * (1.0f - smooth(0.88f, 1.0f, progress));
            const float glide = smooth(-0.48f, 0.38f, std::sin(phase * 0.62f));
            const float flap = 0.13f + glide * 0.90f * std::sin(age * (44.0f + i * 1.8f));
            bird({ m_flockCenter.x + dx * distance + dz * sway, y, m_flockCenter.y + dz * distance - dx * sway },
                m_flockSize * (0.89f + 0.045f * i), m_flockHeading + 0.12f * std::cos(phase),
                0.20f * std::sin(phase), flap, false, 0.82f + 0.075f * i, opacity);
        }
    }
    if (m_kite.active())
    {
        const float age = m_kite.age;
        const float phase = m_kitePhase + m_kiteTurn * age;
        const float x = m_kiteCenter.x + std::cos(phase) * m_kiteRadius + age * 0.66f;
        const float z = m_kiteCenter.y + std::sin(phase) * m_kiteRadius * 0.85f - age * 0.25f;
        const float y = m_kiteHeight + 5.8f * std::sin(phase * 1.8f) + age * 0.20f;
        const float yaw = std::atan2(-m_kiteTurn * m_kiteRadius * std::sin(phase) + 0.66f,
            m_kiteTurn * m_kiteRadius * 0.85f * std::cos(phase) - 0.25f);
        const float stroke = smooth(0.72f, 0.97f, std::cos(age * 0.54f + m_kitePhase));
        const float flap = 0.10f + 0.07f * std::sin(phase * 2.6f) + 0.54f * stroke * std::sin(age * 11.8f);
        const float opacity = smooth(0.0f, 4.2f, age) * (1.0f - smooth(m_kite.duration - 6.0f, m_kite.duration, age));
        bird({ x, y, z }, 0.92f, yaw, std::copysign(0.25f, m_kiteTurn) + 0.13f * std::sin(phase * 2.0f),
            flap, true, 1.0f, opacity);
    }

    if (vertices.empty() || vertices.size() > birdVertexCapacity) return;
    auto* context = Renderer::GetDeviceContext();
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(m_vertices.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    std::copy(vertices.begin(), vertices.end(), static_cast<VERTEX_3D*>(mapped.pData));
    context->Unmap(m_vertices.Get(), 0);

    MATERIAL material{};
    material.Diffuse = { 1, 1, 1, 1 };
    Renderer::SetMaterial(material);
    Renderer::SetObjectOpacity(1.0f);
    Renderer::SetWorldMatrix(XMMatrixIdentity());
    const UINT stride = sizeof(VERTEX_3D), offset = 0;
    context->IASetVertexBuffers(0, 1, m_vertices.GetAddressOf(), &stride, &offset);
    context->IASetInputLayout(m_layout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(m_vertex.Get(), nullptr, 0);
    context->PSSetShader(m_pixel.Get(), nullptr, 0);
    context->Draw(static_cast<UINT>(vertices.size()), 0);
}

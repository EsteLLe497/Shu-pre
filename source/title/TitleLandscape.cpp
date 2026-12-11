// =========================================================
// ファイルの情報[TitleLandscape.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "title/TitleLandscape.h"
#include "world/Scenery.h"
#include "framework/manager.h"
#include "gameplay/Camera.h"
#include "world/SkyDome.h"
#include <algorithm>

using namespace TitleLandscapeLayout;

// =========================================================
// メッシュは種類ごとに1回だけ読み、配置ごとの複製を避ける
// =========================================================
void TitleLandscape::Init()
{
    // 車内の深度を先に書き、窓以外で隠れる背景の画素処理を減らす。
    m_Layer = 2;
    for (size_t index = 0; index < models.size(); ++index)
    {
        models[index] = Scenery::load(modelPath(static_cast<ModelKind>(index)));
        if (!models[index]) ++failedModels;
    }
    if (!ground.init()) ++failedModels;
    placements = makePlacements();
}

void TitleLandscape::Uninit()
{
    ground.shutdown();
    placements.clear();
    for (auto& model : models) model.reset();
    GameObject::Uninit();
}

void TitleLandscape::Update()
{
    if (scrollPaused) return;
    const auto seconds = Manager::animationDeltaSeconds();
    travel = advanceTravel(travel, scrollSpeed, seconds);
    if (debugRouteMode == DebugRoute::automatic)
        routeDistance = std::max(0.0, std::min(300.0, routeDistance + scrollSpeed * seconds));
}

TitleLandscape::Section TitleLandscape::section() const
{
    if (routeDistance < 150) return Section::fields;
    if (routeDistance < 212) return Section::tunnel;
    if (routeDistance < 250) return Section::exit;
    return Section::lake;
}

void TitleLandscape::jumpTo(Section target)
{
    constexpr double starts[] = { 0, 166, 212, 260 };
    routeDistance = travel = starts[static_cast<size_t>(target)];
}

void TitleLandscape::setDebugRoute(DebugRoute mode)
{
    if (debugRouteMode == mode) return;
    debugRouteMode = mode;
    switch (mode)
    {
    case DebugRoute::automatic: jumpTo(Section::fields); break;
    case DebugRoute::fields: routeDistance = 0; break;
    case DebugRoute::coast: routeDistance = 260; break;
    case DebugRoute::tunnel: routeDistance = 195; break;
    }
}

float TitleLandscape::tunnelShade() const
{
    if (!ground.routeReady() || routeDistance < 150 || routeDistance >= 250) return 0;
    const float ramp = routeDistance < 212 ? static_cast<float>(routeDistance - 150) / 14
        : static_cast<float>(250 - routeDistance) / 38;
    const float t = std::min(1.0f, ramp);
    return t * t * (3 - 2 * t);
}

float TitleLandscape::coastalLightBlend() const
{
    if (!ground.coastReady()) return 0;
    const float t = std::clamp(static_cast<float>((routeDistance - 212) / 14), 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

void TitleLandscape::drawPlacement(const Placement& placement, float zOffset)
{
    auto& model = models[static_cast<size_t>(placement.kind)];
    if (!model) return;
    // 正規化されたモデルの下端を地面に合わせる。
    const bool rice = placement.kind == ModelKind::rice;
    const float height = placement.size * (rice ? 0.34f : 1.0f);
    const float centerY = placement.position.y + model->halfExtents().y * height;
    const auto world = XMMatrixScaling(placement.size * (rice ? 0.88f : 1.0f), height,
        placement.size * (rice ? 0.77f : 1.0f))
        * XMMatrixRotationY(placement.yaw)
        * XMMatrixTranslation(placement.position.x, centerY, placement.position.z + zOffset);
    if (Scenery::visible(*model, world)) Scenery::draw(*model, world, true);
}

// =========================================================
// 山を同心状に重ねる。モデルと頂点は共有し、稜線だけ角度を変える
// =========================================================
void TitleLandscape::drawMountains()
{
    auto& model = models[static_cast<size_t>(ModelKind::mountain)];
    if (!model) return;
    constexpr float groundAlignment = 17.7f / 900.0f;
    constexpr float layerYawDegrees = 37.0f;
    for (int layer = 0; layer < mountains.layers; ++layer)
    {
        const float width = 2 * (mountains.distance + layer * mountains.spacing);
        const float height = width * mountains.height;
        const float yaw = XMConvertToRadians(mountains.rotation + layer * layerYawDegrees);
        const auto world = XMMatrixScaling(width, height, width) * XMMatrixRotationY(yaw)
            * XMMatrixTranslation(0, mountains.verticalOffset - height * groundAlignment, 0);
        if (Scenery::visible(*model, world)) Scenery::draw(*model, world, true);
    }
}

// =========================================================
// 車体の深度で自然に窓抜き。視界外は省き、同じ素材をインスタンス描画
// =========================================================
void TitleLandscape::Draw()
{
    auto* camera = Manager::GetGameObj<Camera>();
    if (!camera) return;
    // 車内の構図を変えずに、窓の中の地平線だけをアート調整する。
    const auto originalView = camera->GetViewMatrix();
    const auto exteriorView = XMLoadFloat4x4(&rideInverse) * originalView
        * XMMatrixRotationX(-XMConvertToRadians(horizonPitch));
    Renderer::SetViewMatrix(exteriorView);
    Scenery::begin(exteriorView, camera->projectionMatrix(), 0);
    const bool fields = !ground.routeReady() || routeDistance < 166;
    const bool coast = ground.routeReady() && routeDistance >= 226;
    if (fields)
    {
        const auto eye = XMMatrixInverse(nullptr, exteriorView).r[3];
        Renderer::SetCameraPosition({ XMVectorGetX(eye), XMVectorGetY(eye), XMVectorGetZ(eye) });
        ground.draw(static_cast<float>(travel));
        Renderer::SetCameraPosition(camera->renderPosition());
        for (int repeat = -1; repeat <= 2; ++repeat)
        {
            const float zOffset = repeat * loopLength - static_cast<float>(travel);
            for (const auto& placement : placements) drawPlacement(placement, zOffset);
        }
    }
    bool coastDrawn = false;
    if (coast)
    {
        const auto eye = XMMatrixInverse(nullptr, exteriorView).r[3];
        Renderer::SetCameraPosition({ XMVectorGetX(eye), XMVectorGetY(eye), XMVectorGetZ(eye) });
        coastDrawn = ground.drawCoast(static_cast<float>(travel));
        if (!coastDrawn) ground.drawLake(static_cast<float>(routeDistance - 226));
        Renderer::SetCameraPosition(camera->renderPosition());
    }
    if (!coastDrawn && (fields || coast)) drawMountains();
    // バッチを車窓用の行列のまま描き切り、空にも同じ見下ろし角を使う。
    Scenery::flush();
    if (!coastDrawn && (fields || coast))
        if (auto* sky = Manager::GetGameObj<SkyDome>()) sky->Draw();
    if (routeDistance >= 150 && !coast)
        ground.drawTunnel(std::max(-80.0f, 14.0f - 2.2f * static_cast<float>(routeDistance - 150)), static_cast<float>(travel));
    if (section() == Section::exit)
    {
        const float distance = static_cast<float>(routeDistance);
        const float t = distance < 226 ? (distance - 212) / 14 : (250 - distance) / 24;
        ground.drawExitLight(t * t * (3 - 2 * t));
    }
    Renderer::SetViewMatrix(originalView);
    Scenery::begin(originalView, camera->projectionMatrix(), 0);
}

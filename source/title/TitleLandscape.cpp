// =========================================================
// ファイルの情報[TitleLandscape.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "title/TitleLandscape.h"
#include "framework/RuntimeProfiler.h"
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
    if (debugRouteMode == DebugRoute::automatic) route.advance(seconds);
}

TitleLandscape::Section TitleLandscape::section() const
{
    if (debugRouteMode == DebugRoute::fields) return Section::fields;
    if (debugRouteMode == DebugRoute::coast) return Section::lake;
    if (debugRouteMode == DebugRoute::tunnel) return Section::tunnel;
    return route.section();
}

void TitleLandscape::jumpTo(Section target)
{
    route.jumpTo(target, route.towardCoast());
}

void TitleLandscape::setDebugRoute(DebugRoute mode)
{
    if (debugRouteMode == mode) return;
    debugRouteMode = mode;
    if (mode == DebugRoute::automatic) route.jumpTo(Section::fields);
}

float TitleLandscape::tunnelShade() const
{
    if (!ground.routeReady()) return 0;
    if (debugRouteMode == DebugRoute::tunnel) return 1;
    const auto current = section();
    const float t = current == Section::tunnel ? std::min(1.0f, route.progress() / 0.23f)
        : current == Section::exit ? 1.0f - route.progress() : 0.0f;
    return t * t * (3 - 2 * t);
}

float TitleLandscape::coastalLightBlend() const
{
    if (!ground.coastReady()) return 0;
    if (section() == Section::lake) return 1;
    if (section() == Section::fields || debugRouteMode == DebugRoute::tunnel) return 0;
    const float t = section() == Section::exit ? std::min(1.0f, route.progress() / 0.37f) : 0.0f;
    const float blend = t * t * (3 - 2 * t);
    return route.towardCoast() ? blend : 1 - blend;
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
    const auto current = section();
    const float phase = route.progress();
    const bool approach = current == Section::tunnel && phase < 0.26f && debugRouteMode == DebugRoute::automatic;
    const bool emerged = current == Section::exit && phase >= 0.37f;
    const bool exterior = current == Section::fields || current == Section::lake || approach || emerged;
    const bool coastalExterior = current == Section::lake || (approach && !route.towardCoast()) || (emerged && route.towardCoast());
    const bool fields = !ground.routeReady() || (exterior && !coastalExterior);
    const bool coast = ground.routeReady() && exterior && coastalExterior;
    if (fields)
    {
        const auto eye = XMMatrixInverse(nullptr, exteriorView).r[3];
        Renderer::SetCameraPosition({ XMVectorGetX(eye), XMVectorGetY(eye), XMVectorGetZ(eye) });
        ground.draw(static_cast<float>(travel));
        Renderer::SetCameraPosition(camera->renderPosition());
        RuntimeProfiler::beginPass(RuntimeProfiler::Pass::scenery);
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
        if (!coastDrawn) ground.drawLake(static_cast<float>(travel));
        Renderer::SetCameraPosition(camera->renderPosition());
    }
    RuntimeProfiler::beginPass(RuntimeProfiler::Pass::scenery);
    if (!coastDrawn && (fields || coast)) drawMountains();
    // バッチを車窓用の行列のまま描き切り、空にも同じ見下ろし角を使う。
    Scenery::flush();
    RuntimeProfiler::beginPass(RuntimeProfiler::Pass::sky);
    if (!coastDrawn && (fields || coast))
        if (auto* sky = Manager::GetGameObj<SkyDome>()) sky->Draw();
    RuntimeProfiler::beginPass(RuntimeProfiler::Pass::terrain);
    if (current == Section::tunnel || (current == Section::exit && !emerged))
    {
        const float distance = current == Section::exit || debugRouteMode == DebugRoute::tunnel ? 62.0f : phase * 62.0f;
        ground.drawTunnel(std::max(-80.0f, 14.0f - 2.2f * distance), static_cast<float>(travel));
    }
    if (current == Section::exit)
    {
        const float t = phase < 0.37f ? phase / 0.37f : (1.0f - phase) / 0.63f;
        ground.drawExitLight(t * t * (3 - 2 * t));
    }
    Renderer::SetViewMatrix(originalView);
    Scenery::begin(originalView, camera->projectionMatrix(), 0);
}

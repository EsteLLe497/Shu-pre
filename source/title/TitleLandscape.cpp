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
    if (!scrollPaused) travel = advanceTravel(travel, scrollSpeed, Manager::animationDeltaSeconds());
}

void TitleLandscape::drawPlacement(const Placement& placement, float zOffset)
{
    auto& model = models[static_cast<size_t>(placement.kind)];
    if (!model) return;
    // 正規化されたモデルの下端を地面に合わせる。
    const float centerY = placement.position.y + model->halfExtents().y * placement.size;
    const auto world = XMMatrixScaling(placement.size, placement.size, placement.size)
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
    ground.draw(static_cast<float>(travel));
    for (int repeat = -1; repeat <= 2; ++repeat)
    {
        const float zOffset = repeat * loopLength - static_cast<float>(travel);
        for (const auto& placement : placements) drawPlacement(placement, zOffset);
    }
    drawMountains();
    // バッチを車窓用の行列のまま描き切り、空にも同じ見下ろし角を使う。
    Scenery::flush();
    if (auto* sky = Manager::GetGameObj<SkyDome>()) sky->Draw();
    Renderer::SetViewMatrix(originalView);
    Scenery::begin(originalView, camera->projectionMatrix(), 0);
}

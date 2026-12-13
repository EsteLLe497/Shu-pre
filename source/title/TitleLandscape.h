// =========================================================
// ファイルの情報[TitleLandscape.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include "framework/GameObject.h"
#include "title/TitleLandscapeLayout.h"
#include "title/TitleLandscapeGround.h"
#include "title/TitleMountainSettings.h"
#include "title/TitleRoute.h"
#include <array>
#include <memory>
#include <DirectXMath.h>

namespace Scenery { struct Model; }

// 車内は固定し、窓の外の有限区間を再利用して走行を演出する。
class TitleLandscape : public GameObject
{
public:
    void Init() override;
    void Uninit() override;
    void Update() override;
    void Draw() override;
    void setScroll(float speed, bool paused, float pitch)
    { scrollSpeed = speed; scrollPaused = paused; horizonPitch = pitch; }
    unsigned int missingModels() const { return failedModels; }
    float travelDistance() const { return static_cast<float>(travel); }
    using Section = TitleRoute::Section;
    enum class DebugRoute { automatic, fields, coast, tunnel };
    Section section() const;
    void jumpTo(Section section);
    void restart() { travel = 0; route.jumpTo(Section::fields); }
    DebugRoute debugRoute() const { return debugRouteMode; }
    void setDebugRoute(DebugRoute mode);
    float tunnelShade() const;
    float coastalLightBlend() const;
    void setRoute(const TitleRouteSettings& settings) { route.configure(settings); }
    const TitleRoute& routeTiming() const { return route; }
    void setMountains(const TitleMountainSettings& settings) { if (settings.valid()) mountains = settings; }
    void setRideMotion(DirectX::FXMMATRIX inverseMotion) { DirectX::XMStoreFloat4x4(&rideInverse, inverseMotion); }

private:
    void drawPlacement(const TitleLandscapeLayout::Placement& placement, float zOffset);
    void drawMountains();
    std::array<std::shared_ptr<Scenery::Model>, static_cast<size_t>(TitleLandscapeLayout::ModelKind::count)> models;
    std::vector<TitleLandscapeLayout::Placement> placements;
    TitleLandscapeGround ground;
    double travel = 0;
    TitleRoute route;
    DebugRoute debugRouteMode = DebugRoute::automatic;
    float scrollSpeed = 12;
    bool scrollPaused = false;
    float horizonPitch = 12;
    unsigned int failedModels = 0;
    TitleMountainSettings mountains;
    DirectX::XMFLOAT4X4 rideInverse{ 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
};

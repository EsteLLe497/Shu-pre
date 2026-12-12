// =========================================================
// ファイルの情報[Title.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "title/Title.h"
#include "framework/manager.h"
#include "gameplay/Camera.h"
#include "heroine/Heroine.h"
#include "title/TitleTrain.h"
#include "title/TitleLandscape.h"
#include "world/SkyDome.h"
#include "graphics/toon/ToonPreset.h"
#include "editor/graphicsLab/LabLightSettings.h"
#include "framework/input.h"

namespace
{
    Vector3 radians(const Vector3& degrees)
    {
        return degrees * (XM_PI / 180.0f);
    }

    void applyTransform(GameObject& object, const TitleTransform& transform)
    {
        object.SetPosition(transform.position);
        object.SetRotation(radians(transform.rotation));
        object.SetScale(transform.scale);
    }

    // 車窓は本編の空と照明を共有し、タイトル用の夕方の色へ整える。
    void configureEveningSky(SkyDome& sky)
    {
        auto& clock = sky.clock();
        clock.labSunDirection = false;
        auto& light = clock.lighting;
        light.shadows = light.groveRays = false;
        light.ambientOcclusion = true;
        light.aoStrength = 0.76f;
        light.aoRadius = 0.21f;
        light.aoDistance = 15.0f;
        light.exposure = -0.12f;
        light.contrast = 1.035f;
        light.saturation = 1.02f;
        light.bloomThreshold = 1.12f;
        light.bloomStrength = 0.14f;
        light.vignette = 0.19f;
        light.ambient[0] = 0.69f;
        light.ambient[1] = 0.77f;
        light.ambient[2] = 0.96f;
        light.ambientPower = 1.15f;
        light.sun[0] = 1.0f;
        light.sun[1] = 0.57f;
        light.sun[2] = 0.23f;
        light.fog[0] = 0.92f;
        light.fog[1] = 0.36f;
        light.fog[2] = 0.12f;
        // 夕日の色は直射光で表現し、窓から入る空の青みを暗部に残す。
        light.olive = 0.36f;
        light.colorBalance[0] = 1.035f;
        light.colorBalance[1] = 0.975f;
        light.colorBalance[2] = 0.94f;
        light.fogStart = 80;
        light.fogDensity = 0.0015f;
    }
}

// =========================================================
// Gameと同様にManagerへ登録し、タイトルに必要な物だけ生成
// =========================================================
void Title::Init()
{
    settings.load();
    ui.init();
    audio.init();
    introSeconds = exitFadeSeconds = 0;
    lipTabActive = lipZoom = false;
    lipItem = 0;
    lipRangeStart = 0;
    lipRangeEnd = 0.10f;
    pendingAction = TitleUi::Action::none;
    transitionRequested = false;
    camera = Manager::AddGameObj<Camera>();
    landscape = Manager::AddGameObj<TitleLandscape>();
    sky = Manager::AddGameObj<SkyDome>();
    configureEveningSky(*sky);
    train = Manager::AddGameObj<TitleTrain>();
    heroine = Manager::AddGameObj<Heroine>();
    ToonPreset::loadAppearance(heroine->toonSettings());
    // Sitting専用モーションと目のボーンを持つヒロインを指定する。
    if (heroine->setModel("asset/model/Player_Movement/heroine.fbx"))
        sittingReady = heroine->sit(true);
    status = sittingReady ? u8"座りモーションをループ再生中。" : heroine->modelStatus();
    auto& look = heroine->lookAt().settings;
    look.enabled = true;
    look.eyesEnabled = true;
    look.closeEyesWhenNear = false;
    look.maxDistance = 30;
    applySettings();
    Input::SetMouseCapture(false);
}

void Title::Uninit()
{
    audio.shutdown();
    ui.shutdown();
    atmosphere.shutdown();
    shadow.shutdown();
    // 実体の破棄はManagerが担当する。ゲーム開始時は通常の入力へ戻す。
    camera = nullptr;
    train = nullptr;
    heroine = nullptr;
    landscape = nullptr;
    sky = nullptr;
}

void Title::applySettings()
{
    if (!settings.valid() || !camera || !heroine || !train) return;
    applyTransform(*train, settings.train);
    applyTransform(*heroine, settings.heroine);
    heroine->hairWind().settings = settings.hairWind;
    auto& appearance = heroine->toonSettings();
    appearance.faceFillStrength = settings.lighting.faceFill;
    appearance.faceFillWarmth = settings.lighting.faceWarmth;
    appearance.faceFillRadius = settings.lighting.faceRadius;
    const auto& motion = trainMotion.pose();
    const auto cameraRotation = radians(settings.cameraRotation);
    const auto cameraBasis = XMMatrixRotationRollPitchYaw(cameraRotation.x, cameraRotation.y, cameraRotation.z);
    XMFLOAT3 eyeOffset;
    XMStoreFloat3(&eyeOffset, XMVector3TransformNormal(
        XMVectorSet(motion.eyePosition.x, motion.eyePosition.y, motion.eyePosition.z, 0), cameraBasis));
    camera->setFixedView(settings.cameraPosition + Vector3{ eyeOffset.x,eyeOffset.y,eyeOffset.z },
        cameraRotation + radians(motion.eyeRotation),
        XMConvertToRadians(settings.fieldOfView));
    if (editorOpen && lipTabActive && lipZoom && heroine->gesturesReady())
    {
        const auto focus = heroine->mouthPosition({ 0, 0.015f, 0 });
        const auto view = focus - settings.cameraPosition;
        const float horizontal = std::hypot(view.x, view.z);
        if (horizontal > 0.1f)
            camera->setFixedView(focus - view * 0.55f,
                { std::atan2(-view.y, horizontal), std::atan2(view.x, view.z), 0 }, XMConvertToRadians(23.0f));
    }
    // 描画時のモデル回転を含めて、カメラの右を髪のモデル空間へ移す。
    const auto heroineWorld = XMMatrixRotationY(XM_PI + heroine->toonSettings().modelYaw) * heroine->GetMatrx();
    const auto viewToHeroine = XMMatrixInverse(nullptr, heroineWorld * camera->GetViewMatrix());
    XMFLOAT3 screenRight;
    XMStoreFloat3(&screenRight, XMVector3TransformNormal(XMVectorSet(1, 0, 0, 0), viewToHeroine));
    heroine->hairWind().setDirectionReference(XMConvertToDegrees(std::atan2(-screenRight.z, screenRight.x)));
    heroine->lookAt().settings.enabled = settings.cursorLook;
    heroine->lookAt().settings.eyeResponse = settings.eyeResponse;
    // 眼球より遅く首・頭を回し、先に目で追ってから顔が向くようにする。
    auto& look = heroine->lookAt().settings;
    look.headEnabled = settings.headFollow;
    look.headYawDegrees = settings.headYawDegrees;
    look.headPitchDegrees = settings.headPitchDegrees;
    look.headResponse = settings.headResponse;
    look.neckWeight = settings.neckWeight;
    if (landscape)
    {
        landscape->setScroll(settings.landscapeSpeed, settings.landscapePaused, settings.landscapeHorizonPitch);
        landscape->setRoute(settings.route);
    }
    if (landscape) landscape->setMountains(settings.mountains);
    if (landscape)
    {
        // 車内を基準座標にして車外へ逆変換を適用。車体の影キャッシュも再利用できる。
        const auto rotation = radians(settings.train.rotation);
        const auto basis = XMMatrixRotationRollPitchYaw(rotation.x, rotation.y, rotation.z);
        const auto body = radians(motion.bodyRotation);
        const auto& pivot = settings.train.position;
        const auto bodyWorld = XMMatrixTranslation(-pivot.x, -pivot.y, -pivot.z)
            * XMMatrixTranspose(basis) * XMMatrixRotationRollPitchYaw(body.x, body.y, body.z)
            * XMMatrixTranslation(motion.bodyPosition.x, motion.bodyPosition.y, motion.bodyPosition.z)
            * basis * XMMatrixTranslation(pivot.x, pivot.y, pivot.z);
        landscape->setRideMotion(XMMatrixInverse(nullptr, bodyWorld));
    }
    // 時刻は夕方に固定し、雲と車窓だけを動かす。
    if (sky)
    {
        // トンネル出口の光に合わせ、海岸では太陽を水平線に近づける。
        const float coast = landscape ? landscape->coastalLightBlend() : 0.0f;
        sky->clock().hour = settings.eveningHour + 1.36f + coast * 0.05f;
        sky->clock().fieldSunset = coast <= 0.0f ? 1.0f : 0.0f;
        sky->clock().sunsetBloom = settings.lighting.sunsetBloom;
        sky->clock().sunsetSpread = settings.lighting.sunsetSpread;
        const float countrysideYaw = settings.train.rotation.y + 172;
        const float coastalYaw = settings.cameraRotation.y + 72.6f;
        sky->clock().orientationYaw = XMConvertToRadians(countrysideYaw
            + coast * std::remainder(coastalYaw - countrysideYaw, 360.0f));
    }
}

// =========================================================
// メニュー操作と口元の拡大中は、プレイヤーのカメラを注視する。
// =========================================================
void Title::updateGaze()
{
    if (!camera || !heroine || !settings.cursorLook || GetFocus() != GetWindow()) return;
    if ((!editorOpen && ui.hasMenuSelection()) || (editorOpen && lipTabActive && lipZoom))
    {
        heroine->setLookTarget(camera->renderPosition());
        return;
    }
    RECT client{};
    POINT cursor{};
    if (!GetClientRect(GetWindow(), &client) || !GetCursorPos(&cursor)
        || !ScreenToClient(GetWindow(), &cursor) || client.right <= 0 || client.bottom <= 0
        || !PtInRect(&client, cursor)) return;
    const float x = 2.0f * cursor.x / client.right - 1.0f;
    const float y = 1.0f - 2.0f * cursor.y / client.bottom;
    // 顔の傾きを中央方向に使い、上下の眼球可動域が飽和するのを防ぐ。
    const auto offset = XMVector3TransformNormal(XMVectorSet(
        x * settings.gazeSpread * static_cast<float>(renderWidth()) / renderHeight(),
        y * settings.gazeSpread, 0, 0), XMMatrixInverse(nullptr, camera->GetViewMatrix()));
    XMFLOAT3 point;
    XMStoreFloat3(&point, offset);
    const auto& origin = heroine->lookOrigin();
    const float distance = std::max(0.5f, (camera->renderPosition() - origin).lenght());
    heroine->setLookTarget(origin + heroine->lookForward() * distance + Vector3{ point.x, point.y, point.z });
}

void Title::Update()
{
    ui.update(Manager::animationDeltaSeconds());
    trainMotion.update(Manager::animationDeltaSeconds(),
        settings.landscapePaused ? 0 : settings.landscapeSpeed, settings.trainMotion);
    atmosphere.update(Manager::animationDeltaSeconds(), settings.atmosphere);
    applySettings();
    if (camera && heroine) audio.update(*camera, *heroine, Manager::animationDeltaSeconds(), settings.audio);
    updateGaze();
}

void Title::Draw()
{
    // 3D描画はManagerの共通レイヤー、調整UIはdrawEditorで処理する。
}

void Title::drawShadows(const XMFLOAT4& sun, LabLightingFrame* frame)
{
    const float shade = landscape ? landscape->tunnelShade() : 0;
    if (train)
        train->setWindowLight(1 - shade, landscape ? landscape->coastalLightBlend() * (1 - shade) : 0.0f);
    auto shadows = settings.shadows;
    if (shade >= 0.999f) shadows.enabled = false;
    if (train && heroine && camera) shadow.draw(*train, *heroine, *camera, sun, frame, shadows);
    if (frame)
    {
        frame->sunColor.w *= 1 - shade * 0.92f;
        frame->ambientColor.w *= 1 - shade * 0.32f;
        atmosphere.setLighting(*frame);
    }
}

// 車内の空気は半透明物まで描き終えてから合成する。
void Title::drawAtmosphere()
{
    if (!camera || !train) return;
    auto air = settings.atmosphere;
    const float shade = landscape ? landscape->tunnelShade() : 0;
    // 田園と海岸で同じ夕日の光量を使い、トンネルでは区間の遮光に従う。
    air.shaftStrength *= (1 - shade) * 2.35f;
    air.shaftStrength = std::min(4.0f, air.shaftStrength);
    air.dustBrightness *= 1 - shade;
    atmosphere.draw(*camera, *train, shadow, air);
}

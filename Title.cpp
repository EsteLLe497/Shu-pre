// =========================================================
// ファイルの情報[Title.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "main.h"
#include "renderer.h"
#include "Title.h"
#include "manager.h"
#include "Camera.h"
#include "Heroine.h"
#include "TitleTrain.h"
#include "ToonPreset.h"
#include "input.h"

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
}

// =========================================================
// Gameと同様にManagerへ登録し、タイトルに必要な物だけ生成
// =========================================================
void Title::Init()
{
    settings.load();
    camera = Manager::AddGameObj<Camera>();
    train = Manager::AddGameObj<TitleTrain>();
    heroine = Manager::AddGameObj<Heroine>();
    ToonPreset::loadAppearance(heroine->toonSettings());
    // Sitting専用モーションと目のボーンを持つヒロインを指定する。
    if (heroine->setModel("asset/model/Player_Movement/heroine.fbx"))
        sittingReady = heroine->sit(true);
    status = sittingReady ? "Sitting loop ready." : heroine->modelStatus();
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
    // 実体の破棄はManagerが担当する。ゲーム開始時は通常の入力へ戻す。
    camera = nullptr;
    train = nullptr;
    heroine = nullptr;
    Input::SetMouseCapture(GetFocus() == GetWindow());
}

void Title::applySettings()
{
    if (!settings.valid() || !camera || !heroine || !train) return;
    applyTransform(*train, settings.train);
    applyTransform(*heroine, settings.heroine);
    camera->setFixedView(settings.cameraPosition, radians(settings.cameraRotation),
        XMConvertToRadians(settings.fieldOfView));
    heroine->lookAt().settings.enabled = settings.cursorLook;
    heroine->lookAt().settings.eyeResponse = settings.eyeResponse;
    // 眼球より遅く首・頭を回し、先に目で追ってから顔が向くようにする。
    auto& look = heroine->lookAt().settings;
    look.headEnabled = settings.headFollow;
    look.headYawDegrees = settings.headYawDegrees;
    look.headPitchDegrees = settings.headPitchDegrees;
    look.headResponse = settings.headResponse;
    look.neckWeight = settings.neckWeight;
}

// =========================================================
// カーソルをカメラ平面の注視点へ変換。画面外や非アクティブ時は維持
// =========================================================
void Title::updateCursorLook()
{
    if (!settings.cursorLook || GetFocus() != GetWindow()) return;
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
    const float distance = std::max(0.5f, (settings.cameraPosition - origin).lenght());
    heroine->setLookTarget(origin + heroine->lookForward() * distance + Vector3{ point.x, point.y, point.z });
}

void Title::Update()
{
    applySettings();
    updateCursorLook();
}

void Title::Draw()
{
    // 3D描画はManagerの共通レイヤー、調整UIはdrawEditorで処理する。
}

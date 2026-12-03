// =========================================================
// ファイルの情報[TitleTrain.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "framework/main.h"
#include "graphics/renderer.h"
#include "title/TitleTrain.h"
#include "world/Scenery.h"

// =========================================================
// Game側と共通の背景モデル読み込み・描画を利用
// =========================================================
void TitleTrain::Init()
{
    m_Layer = 1;
    trainModel = Scenery::load("asset/model/Objects/train_inside.fbx");
}

void TitleTrain::Uninit()
{
    trainModel.reset();
    GameObject::Uninit();
}

void TitleTrain::Draw()
{
    if (trainModel) Scenery::draw(*trainModel, GetMatrx(), false);
}

unsigned int TitleTrain::missingTextures() const
{
    return trainModel ? trainModel->mesh.missingTextures() : 0;
}

void TitleTrain::drawShadow()
{
    if (trainModel) trainModel->mesh.drawShadow(GetMatrx());
}

BoundingBox TitleTrain::shadowBounds()
{
    return trainModel ? Scenery::bounds(*trainModel, GetMatrx()) : BoundingBox{};
}

XMFLOAT3 TitleTrain::modelHalfExtents() const
{
    return trainModel ? trainModel->halfExtents() : XMFLOAT3{};
}

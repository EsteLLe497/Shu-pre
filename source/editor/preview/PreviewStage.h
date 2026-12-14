// グリッドとプレビューカメラの設定。
#pragma once

struct PreviewControls;
class PreviewCamera;

namespace PreviewStage
{
    void draw(PreviewControls& controls, PreviewCamera& camera);
}

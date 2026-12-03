// =========================================================
// ファイルの情報[TitleTrain.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include "GameObject.h"
#include <memory>

namespace Scenery { struct Model; }

// 車内は静的GPUメッシュとして一度だけ読み込む。
class TitleTrain : public GameObject
{
public:
    void Init() override;
    void Uninit() override;
    void Draw() override;
    bool ready() const { return static_cast<bool>(trainModel); }
    unsigned int missingTextures() const;

private:
    std::shared_ptr<Scenery::Model> trainModel;
};

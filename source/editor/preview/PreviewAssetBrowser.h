// 素材の検索・選択とドラッグ開始。モデルの再読込は呼び出し元に返す。
#pragma once

#include <functional>
#include <string>
#include <vector>

struct PreviewControls;

namespace PreviewAssetBrowser
{
    bool draw(PreviewControls& controls, const std::vector<std::string>& morphs,
              const std::function<bool(const std::string&)>& selectMotion, bool motionLocked);
}

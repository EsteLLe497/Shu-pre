// メインメニューとショートカット。編集対象に応じて保存・履歴の操作先を切り替える。
#pragma once

#include <functional>
#include <string>
#include <vector>

struct PreviewControls;
struct PreviewTimeline;
class PreviewCamera;
struct ToonSettings;

namespace PreviewMenu
{
    void draw(PreviewTimeline& timeline, PreviewControls& controls, PreviewCamera& camera, ToonSettings& shader,
              const std::vector<std::string>& morphs, const std::function<bool(const std::string&)>& selectMotion);
}

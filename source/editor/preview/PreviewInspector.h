// 選択中の動作、表情、口パク、衣装、質感などのプロパティを編集する。
#pragma once

#include <functional>
#include <string>
#include <vector>

struct PreviewControls;
struct PreviewTimeline;
class PreviewCamera;
struct ToonSettings;

namespace PreviewInspector
{
    void draw(PreviewTimeline& timeline, PreviewControls& controls, PreviewCamera& camera, ToonSettings& shader,
              const std::vector<std::string>& morphs, const std::function<double()>& clipDuration);
}

// タイムラインの表示とヒット判定。編集処理はTimelineEditorに渡す。
#pragma once

#include <functional>
#include <string>
#include <vector>

struct PreviewControls;
struct PreviewTimeline;

namespace TimelineRenderer
{
    void draw(PreviewTimeline& timeline, PreviewControls& controls, const std::vector<std::string>& morphs,
              const std::function<bool(const std::string&)>& selectMotion, const std::function<double()>& clipDuration);
}

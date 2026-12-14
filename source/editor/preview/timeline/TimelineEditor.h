// クリップの配置、移動、トリム、複製、削除と尺の変更。
#pragma once

#include <functional>
#include <string>

#include "graphics/animation/ClipSequence.h"

struct PreviewControls;
struct PreviewTimeline;

namespace TimelineEditor
{
    enum class ClipCommand
    {
        Copy,
        Cut,
        Paste,
        Split,
        Duplicate,
        Delete
    };

    void resizeTimeline(PreviewTimeline& timeline, PreviewControls& controls);
    bool commitClip(PreviewTimeline& timeline, PreviewControls& controls, int index, Sequence::Clip clip);
    void executeClipCommand(PreviewTimeline& timeline, PreviewControls& controls, ClipCommand command);
    void editLane(PreviewTimeline& timeline, PreviewControls& controls, int hit, int edge, float cursor, float scale,
                  float step);
    void dropAsset(PreviewTimeline& timeline, PreviewControls& controls, bool voice, float at,
                   const std::function<bool(const std::string&)>& selectMotion,
                   const std::function<double()>& clipDuration);
    void handleShortcuts(PreviewTimeline& timeline, PreviewControls& controls);
}

#pragma once

struct PreviewTimeline;
struct PreviewControls;

namespace TimelineTracks
{
    constexpr float labelWidth = 144;
    void header(PreviewTimeline& timeline, int track);
    void drawKeys(PreviewTimeline& timeline, PreviewControls& controls);
}

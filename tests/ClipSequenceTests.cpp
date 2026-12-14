#include "graphics/animation/ClipSequence.h"
#include "editor/EditHistory.h"
#include "editor/preview/timeline/ClipSelection.h"
#include "editor/preview/timeline/TimelineView.h"
#include "editor/preview/timeline/Waveform.h"
#include "editor/preview/timeline/TimelineKeys.h"
#include "editor/preview/PreviewBackup.h"
#include <cassert>
#include <cstdio>
using namespace Sequence;

void testView()
{
    TimelineView view;
    view.constrain(120);
    assert(view.first == 0 && view.span == 120);
    view.zoom(120, 0.75f, 4);
    assert(view.timeAt(0.75f) == 90 && view.span == 30);
    assert(view.fractionAt(90) == 0.75f);
    view.first = 119;
    view.constrain(120);
    assert(view.first == 90);
    view.frame(120, 0, 2);
    assert(view.first == 0 && view.span > 2);
    view.frame(120, 119, 120);
    assert(view.timeAt(1) == 120);
    view.zoom(120, 0, 100);
    assert(view.span == 0.1f);
    view.constrain(0.5f);
    assert(view.first >= 0 && view.timeAt(1) <= 0.5f);
}

void testSelection()
{
    List tracks{{"Idle", false, 1, 0, 3, 3}, {"voice.wav", true, 2, 0.5f, 2, 3}, {"Walk", false, 6, 0, 2, 2}};
    ClipSelection selected;
    selected.range(tracks, 2, 2);
    assert(selected.empty());
    selected.range(tracks, 6, 2);
    assert(selected.items().size() == 2 && selected.primary() == 1);
    selected.toggle(0);
    assert(!selected.contains(0) && selected.contains(1));
    selected.toggle(0);
    assert(selected.primary() == 0);
    const auto left = selected.move(tracks, -5);
    assert(left[0].start == 0 && left[1].start == 1 && left[2] == tracks[2]);
    const auto right = selected.move(tracks, 200);
    assert(right[0].end() == limit && right[1].start == 118);
    assert(!valid(selected.move(tracks, 5)));
    auto next = tracks;
    auto copies = selected.duplicate(next);
    assert(valid(next) && next.size() == 5);
    assert(next[3].start == 9 && next[4].start == 8 && next[3].offset == 0.5f);
    copies.erase(next);
    assert(next == tracks && copies.empty());
    next = right;
    selected.duplicate(next);
    assert(!valid(next));
    selected.range(tracks, 4, 6);
    assert(selected.empty());
    selected.range(tracks, 0, 120);
    assert(selected.items().size() == 3);
    selected.erase(tracks);
    assert(tracks.empty());
}

void testClipboard()
{
    List tracks{{"Idle", false, 1, 0.5f, 2, 3}, {"voice.wav", true, 2, 0.25f, 1, 2}};
    ClipSelection selected;
    selected.select(1);
    selected.select(0, true);
    const auto contents = selected.copy(tracks);
    assert(contents[0].start == 1 && contents[1].start == 0);
    assert(tracks[0].start == 1 && tracks[1].start == 2);

    auto collision = tracks;
    ClipSelection::paste(collision, contents, 1);
    assert(!valid(collision));
    auto overLimit = tracks;
    ClipSelection::paste(overLimit, contents, 119);
    assert(!valid(overLimit));

    selected.erase(tracks);
    assert(tracks.empty());
    const auto added = ClipSelection::paste(tracks, contents, 5);
    assert(valid(tracks) && added.primary() == 1 && added.items().size() == 2);
    assert(tracks[0].voice && tracks[0].start == 6 && tracks[0].offset == 0.25f);
    assert(!tracks[1].voice && tracks[1].start == 5 && tracks[1].offset == 0.5f);
    const auto last = ClipSelection::paste(tracks, contents, 118);
    assert(valid(tracks) && last.end(tracks) == limit && tracks.size() == 4);
    assert(contents[0].start == 1 && contents[1].start == 0);
    assert(ClipSelection::paste(tracks, {}, 0).empty() && tracks.size() == 4);
}

void testSplit()
{
    const List source{{"Idle", false, 1, 0.25f, 3, 4}, {"voice.wav", true, 2, 0.5f, 2, 3}};
    ClipSelection selection;
    auto both = source;
    auto right = selection.split(both, 3);
    assert(valid(both) && both.size() == 4 && right.contains(2) && right.contains(3));
    for (bool voice : {false, true})
    {
        for (float time : {2.99f, 3.f, 3.01f})
        {
            const auto mix = sample(both, voice, time);
            assert(mix.first >= 0 && mix.second == -1);
            assert(both[mix.first].local(time) == source[voice ? 1 : 0].local(time));
        }
    }

    selection.select(1);
    auto voiceOnly = source;
    assert(selection.split(voiceOnly, 3).primary() == 2);
    assert(voiceOnly[0] == source[0] && voiceOnly[2].offset == 1.5f);
    assert(selection.split(voiceOnly, 3).empty());
    assert(selection.split(voiceOnly, 2).empty());
    selection.split(voiceOnly, 2.005f);
    assert(!valid(voiceOnly));

    List fade{{"a", false, 0, 0, 2, 2}, {"b", false, 1, 0, 2, 2}};
    selection.clear();
    selection.split(fade, 1.5f);
    assert(!valid(fade));
}

void testWaveform()
{
    const std::vector<float> levels{0, 0.2f, 1, 0.3f};
    assert(Waveform::peak(levels, 100, 0, 0.04f) == 1);
    assert(Waveform::peak(levels, 100, 0.011f, 0.012f) == 0.2f);
    assert(Waveform::peak(levels, 100, 0.031f, 1) == 0.3f);
    assert(Waveform::peak(levels, 100, 1, 2) == 0);
    assert(Waveform::peak({}, 100, 0, 1) == 0);
}

void testTimelineKeys()
{
    TimelineKeys keys;
    keys.origin = {1, 2, 3, 4, 5, 6, 7};
    keys.select(2, false);
    assert(keys.constrain(-3, 10) == -1 && keys.constrain(3, 10) == 1);
    keys.select(3, true);
    keys.select(0, true);
    assert(keys.constrain(5, 10) == 5);
    assert(keys.constrain(8, 10) == 6);
    assert(keys.constrain(-2, 10) == -1);
    keys.select(0, true);
    keys.select(2, false);
    assert(keys.selected.size() == 2);
    keys.select(5, true);
    assert(keys.constrain(3, 10) == 1);
    keys.select(6, false);
    assert(keys.selected.size() == 1 && keys.constrain(-4, 10) == -1);
}

void testBlendCurves()
{
    using Mode = BlendCurve::Mode;
    for (auto mode : {Mode::Linear, Mode::Smooth, Mode::EaseIn, Mode::EaseOut, Mode::Bezier})
    {
        const BlendCurve curve{mode};
        assert(curve.valid() && curve.sample(-1) == 0 && curve.sample(2) == 1);
        float previous = 0;
        for (int i = 1; i <= 100; ++i)
        {
            const float value = curve.sample(i / 100.f);
            assert(value >= previous && value <= 1);
            previous = value;
        }
    }
    assert(BlendCurve{Mode::Smooth}.sample(0.25f) == 0.15625f);
    assert(BlendCurve{Mode::EaseIn}.sample(0.5f) == 0.25f);
    assert(BlendCurve{Mode::EaseOut}.sample(0.5f) == 0.75f);
    BlendCurve curve{Mode::Bezier, 0, 0, 0, 1};
    // x(t) = t^3. At t = 0.5 the time is 0.125 and the weight is 0.5.
    assert(std::abs(curve.sample(0.125f) - 0.5f) < 0.00001f);
    for (bool voice : {false, true})
    {
        List clips{{"B", voice, 1, 0, 2, 2, curve}, {"A", voice, 0, 0, 2, 2}};
        assert(valid(clips));
        assert(std::abs(sample(clips, voice, 1.125f).weight - 0.5f) < 0.00001f);
        clips[0].fadeIn.x1 = 0.6f;
        assert(!valid(clips));
    }
    curve.y2 = 2;
    assert(!curve.valid());
}

void testAutosave()
{
    PreviewBackup timer;
    assert(!timer.tracking());
    assert(!timer.due(0, 0));
    assert(!timer.due(1, 1));
    assert(!timer.due(1, 2.99));
    assert(timer.due(1, 3));
    timer.completed(true, 3);
    assert(!timer.due(1, 30));
    for (int i = 0; i < 15; ++i)
        assert(!timer.due(2 + i, 31 + i));
    assert(timer.due(17, 46));
    timer.completed(false, 46);
    assert(!timer.due(17, 50));
    assert(timer.due(17, 51));
    timer.completed(true, 51);
    assert(!timer.due(17, 60));
    assert(!timer.due(0, 61));
    assert(timer.due(0, 63));
}

int main()
{
    testAutosave();
    testBlendCurves();
    testTimelineKeys();
    testClipboard();
    testSplit();
    testWaveform();
    testView();
    testSelection();
    Clip a{"Idle", false, 0, 0, 3, 4}, b{"Walk", false, 2, 0, 4, 4};
    List clips{b, a, {"a.wav", true, 1, 0, 2, 3}, {"a.wav", true, 2, 0, 3, 3}};
    assert(valid(clips));
    auto mix = sample(clips, false, 2.5f);
    assert(mix.first == 1 && mix.second == 0 && mix.weight == .5f);
    assert(sample(clips, true, 2.5f).weight == .5f);
    assert(sample(clips, true, 5).first == -1);
    assert(sample(clips, false, 3).first == 0);
    assert(sample(clips, false, 7).first == 0);
    assert(sample(clips, false, -1).first == 1);
    assert(!valid({a, b, {"third", false, 2.5f, 0, 4, 4}}));
    assert(!valid({a, {"inside", false, 1, 0, 1, 2}}));
    const auto left = edit(a, -1, 1);
    assert(left.offset == 1 && left.end() == 3 && left.local(1.5f) == 1.5f);
    const auto right = edit(left, 1, 2);
    assert(right.length == 1 && right.offset == 1);
    const auto moved = edit(right, 0, 4);
    assert(moved.start == 4 && moved.local(4.5f) == 1.5f);
    assert(edit(moved, 1, 90).length == 3);
    assert(edit(moved, -1, 0).start == 3);
    assert(edit(a, 0, 150).end() == limit);
    assert(snap(clips, -1, 1.97f, .1f, .04f) == 2);
    assert(snap(clips, -1, 1.97f, 0, .04f) == 1.97f);
    assert(snap(clips, -1, 1.46f, .1f, .05f, .5f) == 1.5f);
    assert(snap({}, -1, .101f, 1.f / 60, 0) == 6 * (1.f / 60));
    EditHistory<List> history;
    List lane{a};
    history.record(lane, true);
    lane[0] = left;
    history.record(lane, true);
    lane[0] = right;
    history.finish();
    assert(history.step(lane, false) && lane[0] == a);
    assert(history.step(lane, true) && lane[0] == right);
    std::puts("ClipSequence tests passed");
}

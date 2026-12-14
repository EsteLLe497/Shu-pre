// =========================================================
// ファイルの情報[TimelineData.h]
//
// 制作者:Masatora Tanaka        日付：2026/11/11
// =========================================================
#pragma once
#include "ClipSelection.h"
#include "TimelineView.h"
#include "TimelineKeys.h"
#include "graphics/animation/ActionSequence.h"

struct PreviewTimeline
{
    static constexpr float frameStep = 1.0f / 60.0f;

    float motionStart = 0;
    Sequence::List clips;
    TimelineView view;
    TimelineKeys keys;
    std::vector<ActionMarker> markers;
    bool openMarkers = false;

    enum Track { Motion, Expression, Effect, Voice, TrackCount };
    bool locked[TrackCount]{};
    bool muted[TrackCount]{};
    bool clipLocked(bool voice) const { return locked[voice ? Voice : Motion]; }
    bool timingLocked() const { return locked[Expression] || locked[Effect] || locked[Motion]; }
    ClipSelection selection;
    Sequence::List clipboard; // アクションの保存・履歴と独立したプレビュー内のコピー
    int edge = 0, snapMode = 1;
    float dragScale = 0, dragX = 0;
    Sequence::List dragOrigin;
    float time = 0.0f;
    float duration = 3.0f;
    float speed = 1.0f;
    bool playing = false;
    bool loop = true;
    bool motionEnabled = true;
    bool faceEnabled = true;
    bool effectEnabled = true;
    int soloTrack = -1; // -1 のときは各レイヤーのオン・オフを使う。

    float faceStart = 0.65f;
    float facePeak = 0.72f;
    float faceEnd = 0.84f;
    float faceStrength = 1.0f;
    BlendCurve faceCurve{BlendCurve::Mode::Smooth};
    float effectStart = 1.0f;

    float playbackEnd() const;

    void advance(float dt);
    void seek(float seconds);
    bool trackEnabled(int track) const;
    float faceWeight() const;
    float effectAge() const;
};

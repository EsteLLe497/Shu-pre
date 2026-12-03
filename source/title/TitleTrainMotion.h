// =========================================================
// ファイルの情報[TitleTrainMotion.h]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#pragma once
#include "framework/Vector3.h"
#include "title/TitleTrainMotionSettings.h"

struct TitleTrainMotionPose
{
    Vector3 bodyPosition{ 0,0,0 }; // 車体ローカルの移動量(m)と回転量(度)。
    Vector3 bodyRotation{ 0,0,0 };
    Vector3 eyePosition{ 0,0,0 };  // カメラローカルの移動量(m)と回転量(度)。
    Vector3 eyeRotation{ 0,0,0 };
};

// 時間と走行速度だけから生成。毎フレームの乱数・メモリ確保は不要。
class TitleTrainMotion
{
public:
    void update(float seconds, float speed, const TitleTrainMotionSettings& settings);
    const TitleTrainMotionPose& pose() const { return current; }

private:
    TitleTrainMotionPose current;
    double elapsed = 0;
    double railDistance = 0;
    double envelope = 0;
};

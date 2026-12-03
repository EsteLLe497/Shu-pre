// =========================================================
// ファイルの情報[TitleLandscapeTests.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "title/TitleLandscapeLayout.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>

int main()
{
    using namespace TitleLandscapeLayout;
    // 境界通過・逆走・長時間再生でも、同じ位置へ連続して戻る。
    assert(std::abs(advanceTravel(511, 12, 0.25f) - 2) < 0.00001);
    assert(std::abs(advanceTravel(1, -12, 0.25f) - 510) < 0.00001);
    assert(advanceTravel(128, 0, 0.1f) == 128);
    assert(advanceTravel(128, 12, 0) == 128);
    double at30 = 0, at60 = 0;
    for (int frame = 0; frame < 30 * 120; ++frame) at30 = advanceTravel(at30, 12, 1.0f / 30);
    for (int frame = 0; frame < 60 * 120; ++frame) at60 = advanceTravel(at60, 12, 1.0f / 60);
    assert(std::abs(at30 - at60) < 0.0001);
    const auto longRun = advanceTravel(0, 12, 86400);
    assert(longRun >= 0 && longRun < loopLength);
    assert(advanceTravel(0, std::numeric_limits<float>::quiet_NaN(), 1) == 0);
    // 車内へ背景物を置かず、読み込み対象を既知の種類に限定する。
    const auto placements = makePlacements();
    bool left = false, right = false;
    for (const auto& placement : placements)
    {
        assert(placement.kind < ModelKind::count && placement.size > 0);
        assert(std::abs(placement.position.x) >= 5);
        assert(std::abs(placement.position.z) <= loopLength / 2);
        left |= placement.position.x < 0;
        right |= placement.position.x > 0;
    }
    assert(left && right && placements.size() < 700);
    std::printf("PASS: scroll wrapping, reverse, pause, frame-rate stability, 24-hour run, %zu placements\n", placements.size());
}

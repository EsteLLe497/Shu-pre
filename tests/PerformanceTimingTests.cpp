#include "ai/events/ConversationEvent.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <vector>
#include "ai/events/PerformanceEvaluator.h"

namespace
{
    using namespace Dialogue;
    // Reference implementation of the original playback policies, without rendering.
    HeroineGesture::Pose oldPreview(const Node& line, int ms, HeroineGesture& gesture)
    {
        const auto cue = sample(line, ms);
        gesture.reset();
        gesture.playDialogue(cue.gesture);
        float remaining = (ms - std::max(0, cue.gestureMs)) * 0.001f;
        while (gesture.active() && remaining > 0)
        {
            gesture.update(std::min(0.1f, remaining));
            remaining -= 0.1f;
        }
        return gesture.offset();
    }

    double difference(HeroineGesture::Pose a, HeroineGesture::Pose b)
    {
        return std::max(std::abs(a.pitch - b.pitch), std::abs(a.roll - b.roll)) * 57.295779513;
    }
}

int main()
{
    using namespace Dialogue;
    Node line;
    line.keys = { {137, Track::gesture, 1}, {223, Track::emotion, 1}, {370, Track::gaze, 2},
        {699, Track::gesture, 2}, {943, Track::emotion, 3}, {1387, Track::gesture, 0},
        {1550, Track::gaze, 0}, {1793, Track::gesture, 1}, {1880, Track::emotion, 0} };
    HeroineGesture::Settings settings;
    std::ifstream input("asset/ai/heroine-gestures.cfg");
    if (!settings.read(input)) return 1;
    // Independent invariants prevent two motionless adapters from passing.
    HeroineGesture check;
    check.settings = settings;
    HeroineExpression expression;
    expression.bind({"Fcl_MTH_Joy","Fcl_BRW_Surprised"});
    evaluatePerformance(line, 698, expression, check);
    const auto prior = check.offset();
    if (prior.pitch > -0.1f || expression.weights().empty()) return 4;
    evaluatePerformance(line, 699, expression, check);
    if (difference(prior,check.offset()) > 0.1) return 5;
    evaluatePerformance(line, 1387, expression, check);
    if (check.offset().roll < 0.05f) return 6;
    evaluatePerformance(line, 1588, expression, check);
    if (check.active()) return 7;
    check.preview(HeroineGestureKind::tilt);
    evaluatePerformance(line, 2300, expression, check);
    if (!check.previewing() || check.kind() != HeroineGestureKind::tilt) return 8;
    std::ofstream trace(".codex-build/performance-timing.csv");
    trace << "fps,ms,old_error_deg,new_error_deg,pitch_rad,roll_rad\n";
    std::printf("fps,samples,old_max_deg,old_mean_deg,new_max_deg,new_mean_deg\n");
    for (int fps : {24, 30, 60, 120})
    {
        HeroineGesture game, preview;
        game.settings = preview.settings = settings;
        double peak = 0, sum = 0, newPeak = 0, newSum = 0;
        int previousMs = 0, lastGesture = -1;
        HeroineGesture live, scrub;
        live.settings = scrub.settings = settings;
        HeroineExpression face, scrubFace;
        face.bind({"Fcl_MTH_Joy","Fcl_BRW_Surprised"});
        scrubFace.bind(face.morphNames());
        for (int frame = 0; frame <= 3 * fps; ++frame)
        {
            const int ms = static_cast<int>(std::lround(1000.0 * frame / fps));
            game.update((ms - previousMs) * 0.001f);
            previousMs = ms;
            const auto cue = sample(line, ms);
            if (cue.gestureMs > lastGesture)
            {
                game.playDialogue(cue.gesture);
                lastGesture = cue.gestureMs;
            }
            const double oldError = difference(oldPreview(line, ms, preview), game.offset());
            peak = std::max(peak, oldError);
            sum += oldError;
            const auto play = evaluatePerformance(line, ms, face, live);
            live.update(1.0f / fps);
            face.update(1.0f / fps);
            evaluatePerformance(line, 3000 - ms, scrubFace, scrub);
            const auto seek = evaluatePerformance(line, ms, scrubFace, scrub);
            if (play.gaze != cue.gaze || play.gaze != seek.gaze || play.emotion != cue.emotion || face.weights() != scrubFace.weights()) return 2;
            const double error = difference(live.offset(), scrub.offset());
            newPeak = std::max(newPeak, error);
            newSum += error;
            trace << fps << ',' << ms << ',' << oldError << ',' << error << ','
                << live.offset().pitch << ',' << live.offset().roll << '\n';
        }
        const int count = fps * 3 + 1;
        std::printf("%d,%d,%.6f,%.6f,%.6f,%.6f\n",fps,count,peak,sum/count,newPeak,newSum/count);
        if (newPeak > 0.0001) return 3;
    }
}

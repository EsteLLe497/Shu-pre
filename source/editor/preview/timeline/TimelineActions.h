// アクションと編集状態の変換、保存、履歴の記録。
#pragma once

#include <functional>
#include <string>
#include <vector>

struct PreviewControls;
struct PreviewTimeline;
struct ActionSequence;

namespace TimelineActions
{
    ActionSequence captureAction(const PreviewTimeline& timeline, const PreviewControls& controls,
                                 const std::vector<std::string>& morphs);
    void saveAction(PreviewTimeline& timeline, PreviewControls& controls, const std::vector<std::string>& morphs);
    const char* applyAction(const ActionSequence& action, PreviewTimeline& timeline, PreviewControls& controls,
                            const std::vector<std::string>& morphs,
                            const std::function<bool(const std::string&)>& selectMotion,
                            const std::function<double()>& clipDuration = {});
    void recordHistory(ActionSequence& before, const PreviewTimeline& timeline, PreviewControls& controls,
                       const std::vector<std::string>& morphs);

    void restoreHistory(PreviewTimeline& timeline, PreviewControls& controls, const std::vector<std::string>& morphs,
                        const std::function<bool(const std::string&)>& selectMotion, bool redo);
}

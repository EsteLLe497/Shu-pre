#include "framework/main.h"
#include "editor/preview/timeline/TimelineNavigation.h"
#include "editor/preview/timeline/TimelineData.h"
#include "imgui/imgui.h"
#include "editor/preview/timeline/TimelineMarkers.h"
#include <cmath>

namespace
{
    float tickInterval(float span, float width)
    {
        const float minimum = span * 75.0f / width;
        const float unit = powf(10.0f, floorf(log10f(minimum)));
        for (float factor : {1.f, 2.f, 5.f})
            if (unit * factor >= minimum)
                return unit * factor;
        return unit * 10;
    }

    void changeView(PreviewTimeline& timeline, float left, float width)
    {
        auto& view = timeline.view;
        const auto& io = ImGui::GetIO();
        const float pivot = (io.MousePos.x - left) / width;
        if (ImGui::IsWindowHovered() && pivot >= 0 && pivot <= 1 && !ImGui::IsMouseDown(0))
        {
            if (io.MouseWheel != 0 && (io.KeyCtrl || ImGui::IsItemHovered()))
                view.zoom(timeline.duration, pivot, powf(1.25f, io.MouseWheel));
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle))
                view.panning = true;
        }
        if (view.panning)
        {
            view.first -= io.MouseDelta.x / width * view.span;
            view.constrain(timeline.duration);
            view.panning = ImGui::IsMouseDown(ImGuiMouseButton_Middle);
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        }
    }

    void selectRange(PreviewTimeline& timeline, float fraction)
    {
        auto& view = timeline.view;
        const float time = view.timeAt(fmaxf(0, fminf(1, fraction)));
        if (ImGui::IsItemActivated())
        {
            timeline.playing = false;
            view.anchor = time;
            view.ranging = true;
            view.rangeDragged = false;
        }
        if (!view.ranging)
            return;
        timeline.seek(time);
        if (fabsf(time - view.anchor) * ImGui::GetItemRectSize().x > 3 * view.span)
        {
            view.rangeDragged = true;
            timeline.selection.range(timeline.clips, view.anchor, time);
        }
        else if (view.rangeDragged)
            timeline.selection.clear();
        if (!ImGui::IsMouseDown(0))
            view.ranging = false;
    }
}

void TimelineNavigation::drawToolbar(PreviewTimeline& timeline)
{
    auto& view = timeline.view;
    view.constrain(timeline.duration);
    const float pivot = fmaxf(0, fminf(1, view.fractionAt(timeline.time)));
    if (ImGui::Button("-##Zoom"))
        view.zoom(timeline.duration, pivot, 0.5f);
    ImGui::SameLine();
    if (ImGui::Button("+##Zoom"))
        view.zoom(timeline.duration, pivot, 2);
    ImGui::SameLine();
    if (ImGui::Button(u8"全体"))
    {
        view.fit = true;
        view.constrain(timeline.duration);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(timeline.selection.empty());
    if (ImGui::Button(u8"選択に合わせる"))
        view.frame(timeline.duration, timeline.selection.start(timeline.clips), timeline.selection.end(timeline.clips));
    ImGui::EndDisabled();
    ImGui::SameLine();
    TimelineMarkers::drawMenu(timeline);
    ImGui::SameLine();
    ImGui::TextDisabled(u8"%d 本  %.1fx", static_cast<int>(timeline.selection.items().size()),
                        timeline.duration / view.span);
    if (!view.fit)
    {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(fminf(235, fmaxf(100, ImGui::GetContentRegionAvail().x)));
        ImGui::SliderFloat("##HorizontalScroll", &view.first, 0, timeline.duration - view.span, "%.2f s",
                           ImGuiSliderFlags_AlwaysClamp);
    }
}

void TimelineNavigation::drawRuler(PreviewTimeline& timeline, float labelWidth)
{
    auto& view = timeline.view;
    ImGui::TextDisabled(u8"範囲選択");
    ImGui::SameLine(labelWidth);
    const float width = fmaxf(1, ImGui::GetContentRegionAvail().x);
    ImGui::InvisibleButton("##TimeRuler", {width, 19});
    const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    changeView(timeline, a.x, width);
    const float fraction = (ImGui::GetIO().MousePos.x - a.x) / width;
    selectRange(timeline, fraction);

    auto* draw = ImGui::GetWindowDrawList();
    const auto x = [&](float time) { return a.x + width * view.fractionAt(time); };
    draw->PushClipRect(a, b, true);
    draw->AddRectFilled(a, b, IM_COL32(17, 24, 34, 255));
    const float step = tickInterval(view.span, width);
    for (int i = static_cast<int>(floorf(view.first / step)); i * step < view.timeAt(1); ++i)
    {
        const float left = x(i * step);
        draw->AddLine({left, a.y + 4}, {left, b.y}, IM_COL32(142, 162, 183, 255));
        char text[32];
        sprintf_s(text, step < 1 ? "%.2f s" : "%.0f s", i * step);
        draw->AddText({left + 4, a.y + 2}, IM_COL32(183, 208, 226, 255), text);
    }
    if (view.ranging)
        draw->AddRectFilled({x(fminf(view.anchor, timeline.time)), a.y}, {x(fmaxf(view.anchor, timeline.time)), b.y},
                            IM_COL32(75, 211, 203, 100));
    const float head = x(timeline.time);
    draw->AddTriangleFilled({head - 5, a.y}, {head + 5, a.y}, {head, a.y + 8}, IM_COL32_WHITE);
    draw->PopClipRect();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(u8"%.3f 秒   ドラッグで範囲選択 / ホイールで拡縮 / 中ドラッグで移動", view.timeAt(fraction));
    TimelineMarkers::drawFlags(timeline);
}

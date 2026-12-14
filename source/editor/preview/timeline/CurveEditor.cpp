#include "framework/main.h"
#include "editor/preview/timeline/CurveEditor.h"
#include "graphics/animation/BlendCurve.h"
#include "imgui/imgui.h"
#include <algorithm>
#include <cmath>

namespace
{
    constexpr ImU32 accent = IM_COL32(103, 224, 209, 255);
    constexpr ImU32 handle = IM_COL32(255, 193, 98, 255);

    struct Graph
    {
        ImVec2 origin;
        float width, height;

        ImVec2 point(float x, float y) const
        {
            return {origin.x + x * width, origin.y + (1 - y) * height};
        }

        float time(float x) const
        {
            return std::max(0.f, std::min(1.f, (x - origin.x) / width));
        }

        float weight(float y) const
        {
            return std::max(0.f, std::min(1.f, 1 - (y - origin.y) / height));
        }
    };

    float distanceSquared(ImVec2 a, ImVec2 b)
    {
        const float dx = a.x - b.x, dy = a.y - b.y;
        return dx * dx + dy * dy;
    }

    void editHandles(const Graph& graph, BlendCurve& curve)
    {
        const auto mouse = ImGui::GetIO().MousePos;
        const float first = distanceSquared(mouse, graph.point(curve.x1, curve.y1));
        const float second = distanceSquared(mouse, graph.point(curve.x2, curve.y2));
        const bool nearHandle = std::min(first, second) <= 144;
        const ImGuiID id = ImGui::GetID("Handle");
        auto* state = ImGui::GetStateStorage();
        if (ImGui::IsItemActivated())
        {
            const int hit = first <= second ? 1 : 2;
            state->SetInt(id, nearHandle ? hit : 0);
            const auto center = hit == 1 ? graph.point(curve.x1, curve.y1) : graph.point(curve.x2, curve.y2);
            state->SetFloat(ImGui::GetID("OffsetX"), center.x - mouse.x);
            state->SetFloat(ImGui::GetID("OffsetY"), center.y - mouse.y);
        }

        const int active = state->GetInt(id);
        if (nearHandle && ImGui::IsItemHovered())
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (!active || (!ImGui::IsItemActive() && !ImGui::IsItemDeactivated()))
            return;

        const float x = graph.time(mouse.x + state->GetFloat(ImGui::GetID("OffsetX")));
        const float y = graph.weight(mouse.y + state->GetFloat(ImGui::GetID("OffsetY")));
        if (active == 1)
        {
            curve.x1 = std::min(x, curve.x2);
            curve.y1 = y;
        }
        else
        {
            curve.x2 = std::max(x, curve.x1);
            curve.y2 = y;
        }
    }

    void drawGraph(BlendCurve& curve)
    {
        const bool bezier = curve.mode == BlendCurve::Mode::Bezier;
        const float width = std::max(40.f, ImGui::GetContentRegionAvail().x);
        const float height = bezier ? 130.f : 78.f;
        ImGui::InvisibleButton("Graph", {width, height});
        const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        const Graph graph{{a.x + 9, a.y + 9}, width - 18, height - 18};
        if (bezier)
            editHandles(graph, curve);

        auto* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(a, b, IM_COL32(19, 28, 41, 255), 4);
        for (int i = 0; i <= 4; ++i)
        {
            const float t = i / 4.f;
            const auto grid = IM_COL32(61, 75, 94, 150);
            draw->AddLine(graph.point(t, 0), graph.point(t, 1), grid);
            draw->AddLine(graph.point(0, t), graph.point(1, t), grid);
        }
        auto previous = graph.point(0, 0);
        for (int i = 1; i <= 80; ++i)
        {
            const float t = i / 80.f;
            const auto point = graph.point(t, curve.sample(t));
            draw->AddLine(previous, point, accent, 2);
            previous = point;
        }
        if (bezier)
        {
            const auto first = graph.point(curve.x1, curve.y1), second = graph.point(curve.x2, curve.y2);
            draw->AddLine(graph.point(0, 0), first, handle);
            draw->AddLine(graph.point(1, 1), second, handle);
            draw->AddCircleFilled(first, 5, handle);
            draw->AddCircleFilled(second, 5, handle);
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort) || ImGui::IsItemActive())
        {
            const float t = graph.time(ImGui::GetIO().MousePos.x);
            draw->AddCircleFilled(graph.point(t, curve.sample(t)), 3, IM_COL32_WHITE);
            ImGui::SetTooltip(u8"時間 %.1f%%   重み %.1f%%%s", t * 100, curve.sample(t) * 100,
                              bezier ? u8"\nオレンジの点をドラッグして調整" : u8"\nベジェを選ぶと制御点を編集できます");
        }
    }
}

void CurveEditor::draw(const char* label, BlendCurve& curve, const char* hint)
{
    ImGui::PushID(label);
    const char* modes[] = {u8"直線", u8"滑らか", u8"加速", u8"減速", u8"ベジェ"};
    int mode = static_cast<int>(curve.mode);
    ImGui::TextUnformatted(label);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("%s", hint);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(std::min(132.f, std::max(75.f, ImGui::GetContentRegionAvail().x - 58)));
    if (ImGui::Combo("##Mode", &mode, modes, IM_ARRAYSIZE(modes)))
        curve.mode = static_cast<BlendCurve::Mode>(mode);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        ImGui::SetTooltip("%s", hint);
    if (curve.mode == BlendCurve::Mode::Bezier)
    {
        ImGui::SameLine();
        if (ImGui::SmallButton(u8"初期化"))
            curve = BlendCurve{BlendCurve::Mode::Bezier};
    }
    drawGraph(curve);
    ImGui::PopID();
}

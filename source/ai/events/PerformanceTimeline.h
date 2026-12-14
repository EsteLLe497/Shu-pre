#pragma once
#include "ai/events/TimelineEdit.h"
#include "imgui/imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Dialogue
{
    // Keep selection separate from the serialised keys.
    struct Timeline : TimelineEdit
    {
        int lane = 0;
        int dragMs = -1;
        ImVec2 dragStart{};
        bool box = false;
        bool dragging = false;
        Selection prior;
        void clearSelection()
        {
            selected.clear();
            prior.clear();
            dragging = box = false;
            dragMs = -1;
        }
        int values[3]{ 1, 2, 1 };
        float time = 0;
        std::string status;

        bool draw(Node& node, float duration, const std::vector<float>* wave = nullptr,
            float loopStart = 0, float loopEnd = 0)
        {
            const char* lanes[] = { u8"表情", u8"視線", u8"仕草" };
            const char* names[][6] = {
                { u8"通常", u8"笑顔", u8"困る", u8"驚き", u8"怒り" },
                { u8"プレイヤー", u8"正面", u8"左", u8"右", u8"上", u8"下" },
                { u8"なし", u8"うなずく", u8"首かしげ" }
            };
            const int counts[] = { 5, 6, 3 };
            const ImU32 colors[] = { IM_COL32(254,176,110,255), IM_COL32(107,201,242,255), IM_COL32(172,149,251,255) };
            if (!(duration > 0)) return false;
            const int end = std::min(180000, static_cast<int>(std::lround(duration * 1000)));
            const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x);
            const auto top = ImGui::GetCursorScreenPos();
            const float y0 = top.y + (wave ? 24 : 0);
            auto* draw = ImGui::GetWindowDrawList();
            ImGui::InvisibleButton("##cueGrid", {width, y0 - top.y + 56},
                ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
            ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
            const auto& io = ImGui::GetIO();
            const bool hover = ImGui::IsItemHovered();
            const bool active = ImGui::IsItemActive();
            const float mouse = io.MousePos.x - top.x;
            const float cursor = std::max(0.0f, std::min(mouse / width, 1.0f));
            if (hover && !active && io.MouseWheel != 0)
                magnify(std::pow(1.35f, io.MouseWheel), cursor);
            if (active && ImGui::IsMouseDragging(2)) pan(-io.MouseDelta.x / (width * zoom));

            const float total = duration * 1000;
            const float scale = width * zoom / total;
            const float start = total * left;
            auto px = [&](int ms) { return top.x + (ms - start) * scale; };
            const int row = std::min(2, std::max(0, static_cast<int>((io.MousePos.y - y0) / 19)));
            const int mouseMs = static_cast<int>(std::lround(start + mouse / scale));
            const Key* nearest = nullptr;
            float best = 8;
            if (hover && io.MousePos.y >= y0)
                for (const auto& k : node.keys)
                {
                    const float distance = std::abs(px(k.ms) - io.MousePos.x);
                    if (static_cast<int>(k.track) == row && distance < best && k.ms <= end
                        && px(k.ms) >= top.x && px(k.ms) <= top.x + width)
                    { nearest = &k; best = distance; }
                }
            if (nearest && !active) ImGui::SetTooltip(u8"%.3f 秒  %s", nearest->ms / 1000.0f, names[row][nearest->value]);
            if (ImGui::IsItemClicked())
            {
                const bool extend = io.KeyShift || io.KeyCtrl;
                dragging = false;
                dragStart = io.MousePos;
                dragMs = -1;
                box = !nearest && io.MousePos.y >= y0;
                if (io.MousePos.y >= y0) lane = row;
                if (nearest)
                {
                    const Id id{nearest->ms, nearest->track};
                    if (!extend || !selected.erase(id))
                    {
                        if (!extend && !contains(*nearest)) selected.clear();
                        selected.insert(id);
                        dragMs = nearest->ms;
                    }
                    values[row] = nearest->value;
                    time = nearest->ms / 1000.0f;
                }
                else
                {
                    if (!extend) selected.clear();
                    const int target = io.KeyAlt ? mouseMs : snapped(mouseMs, node, scale, false);
                    time = std::max(0, std::min(end, target)) * 0.001f;
                }
                prior = selected;
            }
            const bool released = ImGui::IsItemDeactivated() && ImGui::IsMouseReleased(0);
            const bool tracking = (active && ImGui::IsMouseDown(0)) || released;
            if (!tracking) { dragging = box = false; dragMs = -1; }
            if (dragMs >= 0 && ImGui::IsKeyPressed(ImGuiKey_Escape)) clearSelection();
            if (tracking && (std::abs(io.MousePos.x - dragStart.x) > 3 || std::abs(io.MousePos.y - dragStart.y) > 3))
                dragging = true;
            bool changed = false;
            bool collision = false;
            int delta = 0;
            if (dragging && dragMs >= 0)
            {
                int target = dragMs + static_cast<int>(std::lround((io.MousePos.x - dragStart.x) / scale));
                if (!io.KeyAlt) target = snapped(target, node, scale, true);
                delta = constrain(target - dragMs, end);
                collision = !canMove(node, delta, end);
                time = (dragMs + delta) * 0.001f;
                if (collision) ImGui::SetTooltip(u8"同じ段のキーと重なります");
                if (released)
                {
                    if (collision) time = dragMs * 0.001f;
                    else changed = move(node, delta, end);
                    delta = 0;
                }
            }
            const ImVec2 lo{std::min(io.MousePos.x, dragStart.x), std::min(io.MousePos.y, dragStart.y)};
            const ImVec2 hi{std::max(io.MousePos.x, dragStart.x), std::max(io.MousePos.y, dragStart.y)};
            if (box && dragging)
            {
                selected = prior;
                for (const auto& k : node.keys)
                {
                    const float x = px(k.ms), y = y0 + 9 + 19 * static_cast<int>(k.track);
                    if (x >= top.x && x <= top.x + width && x >= lo.x && x <= hi.x && y >= lo.y && y <= hi.y)
                        selected.emplace(k.ms, k.track);
                }
            }
            if (hover && !active && !io.WantTextInput && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_A))
            {
                selected.clear();
                for (const auto& k : node.keys) if (k.ms <= end) selected.emplace(k.ms, k.track);
            }
            if (!wave && hover && !active && !io.WantTextInput && ImGui::IsKeyChordPressed(ImGuiKey_Delete))
                changed = erase(node);

            draw->PushClipRect(top, {top.x + width, y0 + 56}, true);
            if (wave && !wave->empty())
            {
                draw->AddRectFilled(top, {top.x+width, y0-3}, IM_COL32(29,48,66,255));
                if (loopEnd > loopStart)
                    draw->AddRectFilled({px(static_cast<int>(loopStart*1000)),top.y},
                        {px(static_cast<int>(loopEnd*1000)),y0-3}, IM_COL32(70,213,190,50));
                const size_t count = wave->size();
                for (int i = 0; i < width; ++i)
                {
                    const auto first = std::min(count-1, static_cast<size_t>((left + i / (width*zoom))*count));
                    const auto last = std::min(count, std::max(first+1, static_cast<size_t>((left + (i+1) / (width*zoom))*count)));
                    const float level = *std::max_element(wave->begin()+first, wave->begin()+last);
                    draw->AddLine({top.x+i,y0-4}, {top.x+i,y0-5-18*level}, IM_COL32(107,167,181,210));
                }
            }
            for (int r = 0; r < 3; ++r)
            {
                const float y = y0 + r * 19;
                draw->AddRectFilled({top.x,y},{top.x+width,y+18},r == lane ? IM_COL32(50,68,91,255) : IM_COL32(27,38,55,255),2);
                draw->AddText({top.x+7,y+2}, colors[r], lanes[r]);
            }
            // Use 1, 2, 5 multiples of a decimal unit for readable time labels.
            int unit = 1;
            while (unit * 5 * scale < 80) unit *= 10;
            const int tick = unit * scale >= 80 ? unit : unit * 2 * scale >= 80 ? unit * 2 : unit * 5;
            for (int ms = (static_cast<int>(start)/tick+1)*tick; ms <= end && px(ms) <= top.x+width; ms += tick)
            {
                draw->AddLine({px(ms),y0},{px(ms),y0+56},IM_COL32(190,207,232,40));
                if (wave && px(ms) + 50 < top.x + width)
                {
                    char label[24];
                    std::snprintf(label, sizeof(label), "%.3f", ms / 1000.0);
                    draw->AddText({px(ms)+2,top.y}, IM_COL32(228,240,255,225), label);
                }
            }
            float nextX[3]{width,width,width};
            for (auto k = node.keys.rbegin(); k != node.keys.rend(); ++k)
            {
                const int r = static_cast<int>(k->track);
                const bool chosen = contains(*k);
                const float x = px(k->ms + (chosen ? delta : 0)), y = y0 + r*19;
                if (x < top.x-6 || x > top.x+width+6) continue;
                if (chosen) draw->AddCircleFilled({x,y+9},8, collision ? IM_COL32(255,85,80,255) : IM_COL32_WHITE);
                draw->AddQuadFilled({x,y+2},{x+6,y+9},{x,y+16},{x-6,y+9},colors[r]);
                const char* label = names[r][k->value];
                const float offset = std::max(43.0f,x-top.x+10);
                if (!delta && offset + ImGui::CalcTextSize(label).x + 8 < nextX[r])
                    draw->AddText({top.x+offset,y+2},colors[r],label);
                nextX[r] = x-top.x;
            }
            if (box && dragging)
            {
                draw->AddRectFilled(lo,hi,IM_COL32(100,190,240,45));
                draw->AddRect(lo,hi,IM_COL32(100,190,240,230));
            }
            const int ms = static_cast<int>(std::lround(time*1000));
            draw->AddLine({px(ms),top.y},{px(ms),y0+56}, IM_COL32_WHITE,1.5f);
            draw->PopClipRect();
            ImGui::SetCursorScreenPos({top.x,y0+59});
            ImGui::SetNextItemWidth(65);
            ImGui::Combo("##laneType", &lane, lanes, 3);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(106);
            ImGui::Combo("##cue", &values[lane], names[lane], counts[lane]);
            ImGui::SameLine();
            const auto track = static_cast<Track>(lane);
            auto it = std::find_if(node.keys.begin(), node.keys.end(), [&](const Key& k){ return k.ms == ms && k.track == track; });
            if (ImGui::Button(it == node.keys.end() ? u8"追加" : u8"更新"))
            {
                changed = setKey(node, {ms, track, values[lane]});
                selected.clear();
                status = changed ? "" : u8"上限は256キーです";
            }
            ImGui::SameLine();
            const bool removable = !changed && (!selected.empty() || it != node.keys.end());
            ImGui::BeginDisabled(!removable);
            if (ImGui::Button(u8"削除") && removable)
            {
                if (!selected.empty()) changed = erase(node);
                else { node.keys.erase(it); changed = true; }
            }
            ImGui::EndDisabled();
            if (width >= 585) ImGui::SameLine();
            const char* modes[] = { u8"自由", "10 ms", "100 ms", "24 fps", "30 fps", "60 fps", u8"他のキー" };
            ImGui::SetNextItemWidth(90);
            ImGui::Combo(u8"スナップ", &snap, modes, 7);
            ImGui::SameLine();
            if (ImGui::Button(u8"全体")) { left = 0; zoom = 1; }
            ImGui::SameLine();
            ImGui::Text(u8"%.1fx   選択 %d", zoom, static_cast<int>(selected.size()));
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip(u8"ホイールで拡縮 / 中ドラッグで移動\nCtrl または Shift で複数選択 / Alt で自由移動");
            if (!status.empty()) ImGui::TextUnformatted(status.c_str());
            return changed;
        }
    };
}

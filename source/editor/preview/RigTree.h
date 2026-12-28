#pragma once
#include "animation/rig/HumanoidRig.h"
#include "imgui/imgui.h"
#include <string>
#include <vector>

// Both imported nodes and common slots are stored in parent-first order.
class RigTree
{
    std::vector<unsigned char> expanded;
    ImGuiTextFilter filter;
    std::vector<unsigned char> searchExpanded;
    std::string previousQuery;
    bool previousMissing = false;

public:
    void reset() { expanded.clear(); searchExpanded.clear(); filter.Clear(); }

    void draw(const Rig::Skeleton& rig, const Rig::Skeleton& other, bool raw,
        bool missingOnly, int& selected, bool reveal)
    {
        const int count = raw ? static_cast<int>(rig.nodes.size()) : int(Rig::count);
        const auto parent = [&](int i) { return raw ? rig.nodes[i].parent : Rig::slots[i].parent; };
        const auto part = [&](int i) { return raw ? rig.part(i) : i; };
        const auto label = [&](int i) { return raw ? rig.nodes[i].name.c_str() : Rig::slots[i].label; };
        const auto mapped = [&](int i) {
            const int slot = part(i);
            return slot >= 0 && rig.valid(slot) && other.valid(slot);
        };
        if (expanded.size() != count) expanded.assign(count,1);
        if (reveal) filter.Clear();
        filter.Draw(u8"検索",-48);
        // Searching has its own expansion state so clearing the query restores the original tree.
        if (previousQuery != filter.InputBuf || previousMissing != missingOnly || searchExpanded.size() != count)
        {
            searchExpanded.assign(count,1);
            previousQuery = filter.InputBuf;
            previousMissing = missingOnly;
        }
        auto& branches = (filter.IsActive() || missingOnly) ? searchExpanded : expanded;
        if (ImGui::SmallButton(u8"全展開")) branches.assign(count,1);
        ImGui::SameLine();
        if (ImGui::SmallButton(u8"全て閉じる")) branches.assign(count,0);
        ImGui::SameLine();
        if (ImGui::SmallButton(u8"選択へ")) { reveal = true; filter.Clear(); }

        auto& state = (filter.IsActive() || missingOnly) ? searchExpanded : expanded;
        std::vector<unsigned char> visible(count);
        std::vector<int> child(count+1,-1), sibling(count,-1);
        for (int i = count-1; i >= 0; --i)
        {
            const int slot = part(i);
            const bool match = filter.PassFilter(label(i)) ||
                (slot >= 0 && filter.PassFilter(Rig::slots[slot].id));
            if (match && (!missingOnly || !mapped(i))) visible[i] = true;
            if (reveal && slot == selected)
            {
                visible[i] = true;
                for (int j = parent(i); j >= 0; j = parent(j)) state[j] = true;
            }
            if (!visible[i]) continue;
            const int owner = parent(i) < 0 ? count : parent(i);
            if (owner != count) visible[owner] = true;
            sibling[i] = child[owner];
            child[owner] = i;
        }

        ImGui::Separator();
        ImGui::BeginChild("##nodes",{0,0},0,ImGuiWindowFlags_HorizontalScrollbar);
        if (child[count] < 0) ImGui::TextDisabled(u8"該当する項目なし");
        ImGui::PushStyleVar(ImGuiStyleVar_IndentSpacing,12);
        ImGui::PushStyleColor(ImGuiCol_TreeLines,IM_COL32(96,132,154,205));
        const auto drawChildren = [&](auto&& self, int owner) -> void {
            for (int i = child[owner]; i >= 0; i = sibling[i])
            {
                const int slot = part(i);
                const bool leaf = child[i] < 0;
                const bool ok = mapped(i);
                ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick |
                    ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DrawLinesToNodes;
                if (leaf) flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
                if (slot == selected) flags |= ImGuiTreeNodeFlags_Selected;
                if (!ok) ImGui::PushStyleColor(ImGuiCol_Text,slot < 0 ?
                    IM_COL32(142,158,177,255) : IM_COL32(255,183,77,255));
                ImGui::PushID(i);
                if (!leaf) ImGui::SetNextItemOpen(state[i], ImGuiCond_Always);
                const bool open = ImGui::TreeNodeEx("##node",flags,"%s",label(i));
                if (!ok) ImGui::PopStyleColor();
                if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen() && slot >= 0) selected = slot;
                if (reveal && slot == selected) ImGui::SetScrollHereY();
                ImGui::SetItemTooltip("%s",raw ? label(i) : Rig::slots[i].id);
                if (!leaf) state[i] = open;
                if (open && !leaf) { self(self,i); ImGui::TreePop(); }
                ImGui::PopID();
            }
        };
        drawChildren(drawChildren,count);
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();
        ImGui::EndChild();
    }
};

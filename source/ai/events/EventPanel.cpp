#include "framework/main.h"
#include "graphics/renderer.h"
#include "heroine/HeroineConversation.h"
#include "gameplay/Player.h"
#include "framework/manager.h"
#include "imgui/imgui.h"
#include "ai/events/EventPanel.h"
#include "ai/speech/SpeechPlayback.h"
#include <cstring>

namespace
{
    bool opened = false, initialized = false, dirty = false;
    Dialogue::Event draft;
    std::string owner, editorStatus;
    int selected = 0, nodeIndex = 0;
    bool edit(const char* label, std::string& value, size_t size = 1024, bool multiline = false)
    {
        std::vector<char> buffer(std::max(size, value.size() + 1), 0);
        memcpy(buffer.data(), value.data(), value.size());
        const bool changed = multiline ? ImGui::InputTextMultiline(label, buffer.data(), buffer.size(), { -1, 90 }) : ImGui::InputText(label, buffer.data(), buffer.size());
        if (changed) { value = buffer.data(); dirty = true; } return changed;
    }
    void destination(const char* label, std::string& id, bool allowEnd = true)
    {
        if (ImGui::BeginCombo(label, id.empty() ? u8"終了 → 自由会話" : id.c_str()))
        {
            if (allowEnd && ImGui::Selectable(u8"終了 → 自由会話", id.empty())) { id.clear(); dirty = true; }
            for (const auto& node : draft.nodes)
                if (ImGui::Selectable(node.id.c_str(), node.id == id)) { id = node.id; dirty = true; }
            ImGui::EndCombo();
        }
    }
    void flagEditor(const char* label, std::map<std::string, bool>& values)
    {
        if (!ImGui::TreeNode(label)) return;
        std::string remove;
        for (auto& f : values)
        {
            ImGui::PushID(f.first.c_str());
            if (ImGui::Checkbox(f.first.c_str(), &f.second)) dirty = true;
            ImGui::SameLine(); if (ImGui::SmallButton(u8"削除")) remove = f.first;
            ImGui::PopID();
        }
        if (!remove.empty()) { values.erase(remove); dirty = true; }
        // ImGui ID storage keeps the add field separate for each flag collection.
        static std::map<ImGuiID, std::string> inputs;
        auto& name = inputs[ImGui::GetID("new flag")];
        edit(u8"追加ID", name, 64);
        ImGui::BeginDisabled(!Dialogue::validId(name) || values.size() >= 128);
        if (ImGui::Button(u8"フラグ追加（true）")) { values[name] = true; name.clear(); dirty = true; }
        ImGui::EndDisabled();
        ImGui::TextDisabled(u8"未登録のフラグはfalse。条件のfalseはOFFを要求します。");
        ImGui::TreePop();
    }
    void performance(Dialogue::Node& node)
    {
        int emotion = static_cast<int>(node.emotion), gesture = static_cast<int>(node.gesture);
        if (ImGui::Combo(u8"表情", &emotion, u8"通常\0笑顔\0困る\0驚き\0怒り\0")) { node.emotion = static_cast<HeroineEmotion>(emotion); dirty = true; }
        if (ImGui::Combo(u8"仕草", &gesture, u8"なし\0うなずく\0首をかしげる\0")) { node.gesture = static_cast<HeroineGestureKind>(gesture); dirty = true; }
    }
    void revisit(const char* label, Dialogue::Node& node)
    {
        if (ImGui::TreeNode(label))
        {
            edit(u8"固定台詞（空欄ならなし）", node.text, 1024, true); performance(node); ImGui::TreePop();
        }
    }
    void fresh(HeroineConversation& c)
    {
        draft = {}; owner = c.profile().id; initialized = true; dirty = true; nodeIndex = 0;
        unsigned int number = 1;
        do { draft.id = "event_" + std::to_string(number++); } while (std::any_of(c.events().begin(), c.events().end(), [](const auto& e) { return e.id == draft.id; }));
        draft.title = u8"新しい会話"; draft.entry = "start";
        Dialogue::Node node; node.id = "start"; node.text = u8"少し、話さない？"; draft.nodes.push_back(node);
    }
}

bool Dialogue::EventPanel::isOpen() { return opened; }
void Dialogue::EventPanel::open() { opened = true; }
void Dialogue::EventPanel::close() { opened = false; }

void Dialogue::EventPanel::drawLauncher(HeroineConversation& c)
{
    if (ImGui::Button(u8"会話エディタを開く", { -1, 30 })) open();
    ImGui::TextWrapped(u8"本編: ヒロインの近くでE → 固定会話。再訪は記録・待ち時間で制御します。");
    ImGui::TextWrapped("%s", c.eventStatus().c_str());
}

void Dialogue::EventPanel::drawEditor(HeroineConversation& c)
{
    if (!opened) return;
    if (!initialized) { fresh(c); if (!c.events().empty()) { draft = c.events().front(); dirty = false; } }
    const auto display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize({ std::min(1100.0f, std::max(320.0f, display.x - 24)), std::min(690.0f, std::max(300.0f, display.y - 24)) }, ImGuiCond_Appearing);
    ImGui::SetNextWindowPos({ display.x * 0.5f, display.y * 0.5f }, ImGuiCond_Appearing, { 0.5f, 0.5f });
    if (!ImGui::Begin(u8"会話イベントエディタ", &opened)) { ImGui::End(); return; }
    ImGui::Text(u8"人格: %s / 編集中: %s %s", c.profile().displayName.c_str(), draft.title.c_str(), dirty ? "*" : "");
    const bool wrongOwner = owner != c.profile().id;
    if (wrongOwner) ImGui::TextWrapped(u8"人格が変わりました。「新規」または一覧から読込して切り替えてください。別人格への誤保存は無効です。");
    ImGui::TextWrapped("%s", c.eventStatus().c_str());
    ImGui::TextWrapped("%s", editorStatus.c_str());
    if (ImGui::BeginTable("Event columns", 3, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV))
    {
        ImGui::TableSetupColumn("List", ImGuiTableColumnFlags_WidthFixed, 210);
        ImGui::TableSetupColumn("Edit", ImGuiTableColumnFlags_WidthStretch, 1.7f);
        ImGui::TableSetupColumn("Preview", ImGuiTableColumnFlags_WidthStretch, 1);
        ImGui::TableNextRow(); ImGui::TableSetColumnIndex(0);
        ImGui::BeginChild("Event list", { 0, -1 });
        ImGui::BeginDisabled(c.eventPlayer().active());
        if (ImGui::Button(u8"新規作成", { -1, 0 })) fresh(c);
        if (ImGui::Button(u8"ディスクの一覧を再読込", { -1, 0 })) c.reloadEvents();
        for (size_t i = 0; i < c.events().size(); ++i)
        {
            const auto& e = c.events()[i]; ImGui::PushID(e.id.c_str());
            if (ImGui::Selectable(e.title.c_str(), selected == static_cast<int>(i))) selected = static_cast<int>(i);
            ImGui::TextDisabled("%s", e.id.c_str()); ImGui::PopID();
        }
        ImGui::BeginDisabled(selected < 0 || selected >= static_cast<int>(c.events().size()));
        if (ImGui::Button(u8"選択を読み込む", { -1, 0 }))
        {
            draft = c.events()[selected]; owner = c.profile().id; dirty = false; nodeIndex = 0; editorStatus.clear();
        }
        ImGui::EndDisabled(); ImGui::EndDisabled();
        ImGui::Separator(); ImGui::TextWrapped(u8"新規作成・選択の読込で、未保存の編集を破棄します。* は未保存。プレビューは編集中の内容を使います。保存前に閉じても同じ起動中は編集内容を保持します。");
        ImGui::EndChild();

        ImGui::TableSetColumnIndex(1); ImGui::BeginChild("Edit event", { 0, -1 });
        ImGui::BeginDisabled(c.eventPlayer().active() || wrongOwner);
        edit(u8"イベントID", draft.id, 64); edit(u8"イベント名", draft.title, 256);
        ImGui::TextWrapped(u8"ID変更は別ファイルとして保存します。既存イベントの上書きは同じIDで行います。");
        dirty |= ImGui::Checkbox(u8"有効", &draft.enabled);
        if (ImGui::CollapsingHeader(u8"開始条件・再実行", ImGuiTreeNodeFlags_DefaultOpen))
        {
            int trigger = draft.trigger == "talk" ? 0 : draft.trigger == "enter" ? 1 : 2;
            if (ImGui::Combo(u8"開始きっかけ", &trigger, u8"話しかける（E）\0範囲に入る\0手動のみ\0")) { draft.trigger = trigger == 0 ? "talk" : trigger == 1 ? "enter" : "manual"; dirty = true; }
            dirty |= ImGui::SliderInt(u8"優先度", &draft.priority, 0, 100);
            dirty |= ImGui::DragFloat(u8"半径・会話距離", &draft.radius, 0.1f, 0.1f, 1000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            if (draft.trigger == "enter")
            {
                float position[] = { draft.x, draft.y, draft.z };
                if (ImGui::InputFloat3(u8"範囲中心XYZ", position)) { draft.x = position[0]; draft.y = position[1]; draft.z = position[2]; dirty = true; }
                if (ImGui::Button(u8"プレイヤー現在地を中心にする")) if (auto* p = Manager::GetGameObj<Player>())
                { auto v = p->GetPosition(); draft.x = v.x; draft.y = v.y; draft.z = v.z; dirty = true; }
            }
            flagEditor(u8"必要フラグ", draft.requiresFlags);
            if (ImGui::TreeNode(u8"完了が必要なイベント"))
            {
                for (const auto& event : c.events()) if (event.id != draft.id)
                {
                    auto it = std::find(draft.requiresCompleted.begin(), draft.requiresCompleted.end(), event.id); bool required = it != draft.requiresCompleted.end();
                    if (ImGui::Checkbox(event.id.c_str(), &required)) { if (required) draft.requiresCompleted.push_back(event.id); else draft.requiresCompleted.erase(it); dirty = true; }
                }
                ImGui::TreePop();
            }
            int repeat = draft.repeat == "once" ? 0 : draft.repeat == "cooldown" ? 1 : 2;
            if (ImGui::Combo(u8"再実行", &repeat, u8"本編は一度だけ\0一定時間後に再実行\0毎回（最低1秒間隔）\0")) { draft.repeat = repeat == 0 ? "once" : repeat == 1 ? "cooldown" : "always"; dirty = true; }
            dirty |= ImGui::InputDouble(u8"再実行待ち秒数", &draft.cooldown);
            dirty |= ImGui::InputDouble(u8"再訪待ち秒数（1以上）", &draft.revisitCooldown);
            dirty |= ImGui::InputDouble(u8"直後扱いの秒数", &draft.recentSeconds);
        }
        flagEditor(u8"完了時に更新するフラグ", draft.finishFlags);
        revisit(u8"一度きりの再訪台詞（直後）", draft.revisit);
        revisit(u8"一度きりの再訪台詞（時間経過後）", draft.revisitLater);
        destination(u8"最初の台詞", draft.entry, false);
        ImGui::Separator();
        if (ImGui::Button(u8"台詞を追加") && draft.nodes.size() < 128)
        {
            unsigned int i = 1; std::string id;
            do { id = "line_" + std::to_string(i++); } while (draft.find(id));
            Node n; n.id = id; n.text = u8"ここに台詞を記入"; draft.nodes.push_back(n); nodeIndex = static_cast<int>(draft.nodes.size()) - 1; dirty = true;
        }
        nodeIndex = std::max(0, std::min(nodeIndex, static_cast<int>(draft.nodes.size()) - 1));
        if (ImGui::BeginCombo(u8"編集する台詞", draft.nodes.empty() ? "" : draft.nodes[nodeIndex].id.c_str()))
        {
            for (size_t i = 0; i < draft.nodes.size(); ++i) if (ImGui::Selectable(draft.nodes[i].id.c_str(), static_cast<int>(i) == nodeIndex)) nodeIndex = static_cast<int>(i);
            ImGui::EndCombo();
        }
        if (!draft.nodes.empty())
        {
            auto& n = draft.nodes[nodeIndex];
            const auto oldId = n.id;
            if (edit(u8"台詞ID", n.id, 64))
            {
                if (draft.entry == oldId) draft.entry = n.id;
                for (auto& other : draft.nodes) { if (other.next == oldId) other.next = n.id; for (auto& c : other.choices) if (c.next == oldId) c.next = n.id; }
            }
            edit(u8"固定台詞（240文字まで）", n.text, 1024, true); performance(n);
            if (n.choices.empty()) destination(u8"次の台詞", n.next);
            if (ImGui::Button(u8"選択肢を追加（最大6）") && n.choices.size() < 6)
            { n.next.clear(); n.choices.push_back({ u8"選択肢", "", {} }); dirty = true; }
            int remove = -1;
            for (size_t i = 0; i < n.choices.size(); ++i)
            {
                ImGui::PushID(static_cast<int>(i)); auto& c = n.choices[i];
                ImGui::Separator(); edit(u8"選択肢の文章", c.text, 324); destination(u8"返答の台詞", c.next, false);
                flagEditor(u8"この選択で更新（完了時に確定）", c.flags);
                if (ImGui::SmallButton(u8"この選択肢を削除")) remove = static_cast<int>(i);
                ImGui::PopID();
            }
            if (remove >= 0) { n.choices.erase(n.choices.begin() + remove); dirty = true; }
            if (ImGui::Button(u8"この台詞を削除") && draft.nodes.size() > 1)
            { draft.nodes.erase(draft.nodes.begin() + nodeIndex); nodeIndex = 0; dirty = true; }
        }
        ImGui::EndDisabled(); ImGui::EndChild();

        ImGui::TableSetColumnIndex(2); ImGui::BeginChild("Preview event", { 0, -1 });
        if (c.speech())
        {
            ImGui::TextWrapped("%s", c.speech()->status().c_str());
            if (c.speech()->synchronized()) ImGui::Text(u8"音声: %.2f / %.2f 秒", c.speech()->elapsed(), c.speech()->duration());
        }
        std::string error; const bool valid = validate(draft, error);
        if (!valid) ImGui::TextWrapped(u8"保存・再生できない理由: %s", error.c_str());
        ImGui::TextWrapped(u8"本番の開始判定: %s", c.eventBlocked(draft).empty() ? u8"条件を満たしています（距離・きっかけは別途判定）" : c.eventBlocked(draft).c_str());
        ImGui::BeginDisabled(!valid || wrongOwner || c.eventPlayer().active() || c.profile().id.empty());
        if (ImGui::Button(u8"保存", { -1, 30 }) && c.saveEvent(draft)) { dirty = false; editorStatus = u8"保存済み"; }
        if (ImGui::Button(u8"プレビュー（記録しない）", { -1, 30 })) c.startEvent(draft, true);
        if (ImGui::Button(u8"本番開始（記録する）", { -1, 30 })) c.startEvent(draft);
        ImGui::EndDisabled();
        ImGui::Separator();
        if (const auto* n = c.eventPlayer().node())
        {
            ImGui::TextWrapped("%s", n->text.c_str());
            if (c.voiceBusy()) { ImGui::TextUnformatted(u8"読み上げ準備・再生中"); if (ImGui::Button(u8"音声をスキップ")) c.skipVoice(); }
            ImGui::BeginDisabled(c.voiceBusy());
            if (n->choices.empty()) { if (ImGui::Button(u8"次へ / 終了", { -1, 30 })) c.advanceEvent(); }
            else for (size_t i = 0; i < n->choices.size(); ++i)
            { ImGui::PushID(static_cast<int>(i)); if (ImGui::Button(n->choices[i].text.c_str(), { -1, 30 })) { c.advanceEvent(static_cast<int>(i)); ImGui::PopID(); break; } ImGui::PopID(); }
            ImGui::EndDisabled();
            if (ImGui::Button(u8"再生を中断")) c.cancelEvent();
        }
        auto r = c.eventProgress().events.find(draft.id);
        if (r != c.eventProgress().events.end()) ImGui::Text(u8"開始 %u 回 / 完了 %u 回", r->second.started, r->second.completed);
        static bool confirmReset = false;
        ImGui::Checkbox(u8"デバッグ記録の変更を許可", &confirmReset);
        ImGui::BeginDisabled(!confirmReset || c.eventPlayer().active() || wrongOwner);
        if (ImGui::Button(u8"選択イベントの記録をリセット")) c.resetEventRecord(draft.id);
        ImGui::TextWrapped(u8"共有フラグは連動して消しません。必要なものだけ下で変更してください。");
        for (const auto& f : c.eventProgress().flags)
        { bool value = f.second; if (ImGui::Checkbox(f.first.c_str(), &value)) c.setEventFlag(f.first, value); }
        static std::string flagName; edit(u8"デバッグ追加フラグID", flagName, 64);
        if (ImGui::Button(u8"フラグをONにする")) c.setEventFlag(flagName, true);
        ImGui::EndDisabled(); ImGui::EndChild();
        ImGui::EndTable();
    }
    ImGui::End();
}

void Dialogue::EventPanel::drawPlayback(HeroineConversation& c)
{
    if (opened) return;
    const auto* n = c.eventPlayer().node(); if (!n) return;
    const auto size = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos({ size.x * 0.5f, size.y * 0.48f }, ImGuiCond_Always, { 0.5f, 0 });
    ImGui::SetNextWindowSize({ std::min(500.0f, size.x * 0.8f), 0 });
    if (ImGui::Begin(u8"会話の選択", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
    {
        ImGui::TextWrapped("%s", c.eventPlayer().event().title.c_str());
        if (c.voiceBusy()) { ImGui::TextUnformatted(u8"読み上げ準備・再生中"); if (ImGui::Button(u8"音声をスキップ")) c.skipVoice(); }
        ImGui::BeginDisabled(c.voiceBusy());
        if (n->choices.empty())
        {
            if (ImGui::Button(u8"次へ / 終了（Enter）", { -1, 32 }) || (!c.voiceBusy() && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Enter, false))) c.advanceEvent();
        }
        else for (size_t i = 0; i < n->choices.size(); ++i)
        {
            const auto label = std::to_string(i + 1) + ". " + n->choices[i].text;
            if (ImGui::Button(label.c_str(), { -1, 32 }) || (!c.voiceBusy() && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(static_cast<ImGuiKey>(ImGuiKey_1 + i), false))) { c.advanceEvent(static_cast<int>(i)); break; }
        }
        ImGui::EndDisabled();
        if (ImGui::Button(u8"中断（完了にはしない）")) c.cancelEvent();
    }
    ImGui::End();
}

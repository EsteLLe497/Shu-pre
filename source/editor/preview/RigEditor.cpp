#include "framework/main.h"
#include "editor/preview/RigEditor.h"
#include "editor/preview/PreviewCamera.h"
#include "editor/preview/PreviewGrid.h"
#include "editor/preview/PoseOverlay.h"
#include "editor/preview/PoseGhost.h"
#include "graphics/animation/animationModel.h"
#include "graphics/renderer.h"
#include "graphics/toon/ToonShader.h"
#include "heroine/HeroineAnimationAssets.h"
#include "animation/rig/RigProfile.h"
#include "imgui/imgui.h"
#include <commdlg.h>
#include <filesystem>
#include <cmath>
#include <set>
#pragma comment(lib, "comdlg32.lib")

namespace
{
    namespace fs = std::filesystem;
    using namespace DirectX;
    constexpr ImVec4 accent{0.33f,0.83f,0.94f,1};
    constexpr ImVec4 warning{1,0.70f,0.30f,1};

    void panel(const char* name, float x, float y, float w, float h)
    {
        ImGui::SetNextWindowPos({x,y});
        ImGui::SetNextWindowSize({w,h});
        ImGui::Begin(name, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoCollapse);
    }

    std::string browse()
    {
        wchar_t filename[4096]{};
        OPENFILENAMEW dialog{};
        dialog.lStructSize = sizeof(dialog);
        dialog.hwndOwner = GetWindow();
        dialog.lpstrFilter = L"FBX\0*.fbx\0";
        dialog.lpstrFile = filename;
        dialog.nMaxFile = 4096;
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
        return GetOpenFileNameW(&dialog) ? fs::path(filename).u8string() : std::string{};
    }

    void snapshot(const Rig::Skeleton& rig, float scale, bool rest, std::vector<JointPose>& result)
    {
        result.resize(rig.nodes.size());
        for (int i = 0; i < static_cast<int>(rig.nodes.size()); ++i)
        {
            const auto& node = rig.nodes[i];
            const auto& m = rest ? node.rest : node.world;
            result[i] = {node.name, node.parent, m.a4*scale, m.b4*scale, m.c4*scale, rig.part(i) >= 0};
        }
    }

    void viewport(ID3D11DeviceContext& context, D3D11_VIEWPORT original, XMFLOAT4 rect)
    {
        const auto size = ImGui::GetIO().DisplaySize;
        const float sx = original.Width / size.x, sy = original.Height / size.y;
        original.TopLeftX += rect.x * sx;
        original.TopLeftY += rect.y * sy;
        original.Width = rect.z * sx;
        original.Height = rect.w * sy;
        context.RSSetViewports(1, &original);
    }
}

struct RigEditor::State
{
    std::unique_ptr<const aiScene, decltype(&aiReleaseImport)> clip{nullptr, aiReleaseImport};
    Rig::Skeleton source, target;
    Rig::Settings settings;
    Rig::Pose pose;
    PoseOverlay input, output;
    PoseGhost ghost;
    PreviewCamera camera;
    std::string file, profile, status, modelName;
    std::vector<std::string> motions;
    ImGuiTextFilter search;
    int selected = Rig::hips;
    bool rawTree = false, saveFailed = false;
    bool editSource = false, missingOnly = false, playing = true, rest = false;
    bool dirty = false, compare = true, scrollToSelection = false;
    float time = 0;

    void open(const std::string& path)
    {
        if (path.empty()) return;
        decltype(clip) next(aiImportFile(path.c_str(), aiProcess_ConvertToLeftHanded), aiReleaseImport);
        if (!next || !next->mRootNode || !next->HasAnimations() || !next->mAnimations[0]->mNumChannels)
        {
            status = u8"モーションを読み込めません。アニメーション付きのFBXを選んでください。";
            return;
        }
        clip = std::move(next);
        source.read(*clip, clip->mAnimations[0]);
        target.detect();
        settings = {};
        profile = Rig::profilePath(source, target);
        file = fs::u8path(path).filename().u8string();
        time = 0;
        rest = dirty = saveFailed = false;
        playing = true;
        input.reset();
        output.reset();
        status.clear();
        std::error_code ec;
        if (fs::exists(fs::u8path(profile), ec))
            status = Rig::load(profile, source, target, settings) ? u8"保存済みの設定を適用しました" :
                u8"保存設定が無効です。自動認識を使用中";
    }

    void init(AnimationModel& model, const std::string& path)
    {
        target.read(*model.skeletonScene());
        modelName = fs::u8path(path).filename().u8string();
        input.bones = output.bones = true;
        input.weightedOnly = output.weightedOnly = true;
        camera.lookHeight = .8f;
        // Built-in aliases and discovered files can resolve to the same clip.
        std::set<std::string> seen;
        for (const auto& name : HeroineAnimationAssets::listMotions(path))
        {
            const auto resolved = motionPath(path,name);
            std::error_code ec;
            if (fs::is_regular_file(fs::u8path(resolved),ec) && seen.insert(resolved).second)
                motions.push_back(name);
        }
        if (!motions.empty()) open(motionPath(path, motions.front()));
    }

    std::string motionPath(const std::string& path, const std::string& name) const
    {
        auto dir = fs::u8path(path);
        dir.replace_extension();
        const auto dedicated = dir / "Motions" / fs::u8path(name + ".fbx");
        std::error_code ec;
        if (fs::exists(dedicated,ec)) return dedicated.u8string();
        for (const auto& item : HeroineAnimationAssets::clips)
            if (name == item.name) return item.path;
        return std::string(HeroineAnimationAssets::motionsDirectory) + "/" + name + ".fbx";
    }

    void save()
    {
        if (!clip) return;
        saveFailed = !Rig::save(profile,source,target,settings);
        if (!saveFailed)
        {
            dirty = false;
            status = u8"この骨格ペアの設定を保存しました";
        }
        else status = u8"保存失敗。書き込み先を確認してください";
    }

    bool header(const std::string& path)
    {
        bool keep = true;
        ImGui::BeginDisabled(dirty);
        if (ImGui::Button(u8"編集に戻る")) keep = false;
        ImGui::SameLine();
        ImGui::TextColored(accent,u8"リグ・転送");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetIO().DisplaySize.x * .22f);
        if (ImGui::BeginCombo("##motion",file.empty() ? u8"モーションを選択" : file.c_str()))
        {
            for (const auto& name : motions)
            {
                const auto resolved = motionPath(path,name);
                if (ImGui::Selectable(name.c_str(), file == fs::u8path(resolved).filename().u8string())) open(resolved);
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button(u8"FBXを開く")) open(browse());
        ImGui::SetItemTooltip(u8"転送元のモーションを読み込みます。元ファイルは変更しません");
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!clip);
        if (ImGui::Button(dirty ? u8"設定を保存 *" : u8"設定を保存") ||
            ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S)) save();
        ImGui::SetItemTooltip(u8"Ctrl+S  骨格の対応と補正設定を保存\n%s",profile.c_str());
        ImGui::SameLine();
        if (ImGui::Button(dirty ? u8"変更を破棄" : u8"再読込"))
        {
            saveFailed = false;
            if (Rig::load(profile,source,target,settings)) status = u8"保存した設定に戻しました";
            else
            {
                source.detect();
                target.detect();
                settings = {};
                status = u8"自動認識に戻しました";
            }
            dirty = false;
        }
        ImGui::EndDisabled();
        if (dirty) { ImGui::SameLine(); ImGui::TextColored(warning,u8"保存後に切替可能"); }
        return keep;
    }

    void tree()
    {
        ImGui::TextColored(accent,u8"骨格ツリー");
        if (ImGui::RadioButton(u8"転送元",editSource)) editSource = true;
        ImGui::SameLine();
        if (ImGui::RadioButton(u8"適用先",!editSource)) editSource = false;
        ImGui::Checkbox(u8"実際の階層",&rawTree);
        if (!rawTree) ImGui::Checkbox(u8"未対応のみ",&missingOnly);
        const auto& rig = editSource ? source : target;
        const int n = rig.matched();
        ImGui::Text(u8"%s  %d / %d   %.0f%%", editSource ? u8"転送元" : u8"適用先", n, Rig::count, 100.f*n/Rig::count);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, n == Rig::count ? accent : warning);
        ImGui::ProgressBar(float(n)/Rig::count,{-1,4},"");
        ImGui::PopStyleColor();
        if (rawTree)
        {
            for (int i = 0; i < static_cast<int>(rig.nodes.size()); ++i)
            {
                const auto& node = rig.nodes[i];
                int depth = 0;
                for (int j = node.parent; j >= 0; j = rig.nodes[j].parent) ++depth;
                const float indent = std::min(depth, 12) * 6.f + 4;
                ImGui::Indent(indent);
                ImGui::PushID(i);
                const int part = rig.part(i);
                if (part < 0) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
                if (ImGui::Selectable(node.name.c_str(),part == selected) && part >= 0) selected = part;
                if (part == selected && scrollToSelection) ImGui::SetScrollHereY();
                if (part < 0) ImGui::PopStyleColor();
                ImGui::SetItemTooltip("%s",node.name.c_str());
                ImGui::PopID();
                ImGui::Unindent(indent);
            }
            scrollToSelection = false;
            return;
        }
        ImGui::Separator();
        for (int i = 0; i < Rig::count; ++i)
        {
            const bool ok = source.valid(i) && target.valid(i);
            if (missingOnly && ok) continue;
            ImGui::PushID(i);
            int depth = 0;
            for (int j = Rig::slots[i].parent; j >= 0; j = Rig::slots[j].parent) ++depth;
            ImGui::Indent(8.f*(depth+1));
            if (!ok) ImGui::PushStyleColor(ImGuiCol_Text,warning);
            if (ImGui::Selectable(Rig::slots[i].label,selected == i)) selected = i;
            if (selected == i && scrollToSelection) ImGui::SetScrollHereY();
            ImGui::SetItemTooltip("%s\n%s",Rig::slots[i].id,ok ? u8"対応済み" : u8"両側の割り当てと親子関係を確認");
            if (!ok) ImGui::PopStyleColor();
            ImGui::Unindent(8.f*(depth+1));
            ImGui::PopID();
        }
        scrollToSelection = false;
    }

    void mapping(Rig::Skeleton& rig, bool origin)
    {
        const int index = rig.mapping[selected];
        ImGui::PushID(origin ? "source" : "target");
        ImGui::TextColored(rig.valid(selected) ? accent : warning, origin ? u8"転送元" : u8"適用先");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##bone", index < 0 ? u8"未設定" : rig.nodes[index].name.c_str()))
        {
            if (ImGui::IsWindowAppearing()) search.Clear();
            search.Draw(u8"検索",-48);
            if (ImGui::Selectable(u8"割り当てを解除",index < 0)) { rig.assign(selected,-1); dirty = true; }
            for (int i = 0; i < static_cast<int>(rig.nodes.size()); ++i)
            {
                const auto& name = rig.nodes[i].name;
                if (!search.PassFilter(name.c_str())) continue;
                const int used = rig.part(i);
                ImGui::PushID(i);
                ImGui::BeginDisabled(used >= 0 && used != selected);
                if (ImGui::Selectable(name.c_str(),index == i)) { rig.assign(selected,i); dirty = true; }
                ImGui::EndDisabled();
                if (used >= 0 && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                    ImGui::SetTooltip(u8"%s に割り当て済み",Rig::slots[used].label);
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (index >= 0 && !rig.valid(selected)) ImGui::TextColored(warning,u8"親子関係が一致しません");
        ImGui::PopID();
    }

    void details()
    {
        ImGui::TextColored(accent,u8"ボーン対応");
        ImGui::Text(u8"%s   %s",Rig::slots[selected].label,Rig::slots[selected].id);
        ImGui::BeginDisabled(!clip);
        mapping(source,true);
        mapping(target,false);
        if (ImGui::Button(u8"両側を自動認識")) { source.detect(); target.detect(); dirty = true; }
        ImGui::SetItemTooltip(u8"VRoid・Mixamoの名前から全身の対応を再設定");
        ImGui::SeparatorText(u8"姿勢と移動");
        dirty |= ImGui::Checkbox(u8"腕と脚の角度を補正",&settings.alignLimbs);
        ImGui::SetItemTooltip(u8"AポーズとTポーズの開きの差を補正します");
        dirty |= ImGui::Checkbox(u8"その場で再生",&settings.inPlace);
        ImGui::SetItemTooltip(u8"腰の上下動を残して水平移動を止めます");
        ImGui::BeginDisabled(settings.inPlace);
        ImGui::SetNextItemWidth(-68);
        dirty |= ImGui::SliderFloat(u8"移動量",&settings.travel,0,2,u8"%.2f 倍",ImGuiSliderFlags_AlwaysClamp);
        ImGui::EndDisabled();
        if (source.legLength() > 0 && target.legLength() > 0)
            ImGui::TextDisabled(u8"脚の長さの比   %.3f",target.legLength()/source.legLength());
        else ImGui::TextColored(warning,u8"脚の長さを取得できません");
        ImGui::EndDisabled();
        ImGui::SeparatorText(u8"比較表示");
        if (ImGui::Button(u8"カメラを戻す")) { camera.reset(); camera.lookHeight = .8f; }
        ImGui::SetItemTooltip(u8"右ドラッグで回転、中ドラッグで移動、ホイールで拡大");
        ImGui::Checkbox(u8"左右に並べる",&compare);
        ImGui::Checkbox(u8"適用先のボーン",&output.bones);
        ImGui::Checkbox(u8"ゴースト",&output.ghost);
        ImGui::SetItemTooltip(u8"適用先の基準姿勢をオレンジで重ねます");
        if (output.ghost)
        {
            ImGui::SetNextItemWidth(-58);
            ImGui::SliderFloat(u8"濃さ",&output.opacity,.05f,.9f,"%.2f",ImGuiSliderFlags_AlwaysClamp);
            if (!output.meshAvailable) ImGui::TextWrapped(u8"骨格で比較中");
        }
        if (!status.empty() && (!dirty || saveFailed)) ImGui::TextWrapped("%s",status.c_str());
    }

    void transport()
    {
        const float duration = static_cast<float>(source.duration);
        if (!ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Space,false))
        {
            playing = !playing;
            rest = false;
        }
        if (ImGui::Button(playing && !rest ? u8"一時停止" : u8"再生", {82,0}))
        {
            playing = rest || !playing;
            rest = false;
        }
        ImGui::SetItemTooltip(u8"Space  再生 / 一時停止");
        ImGui::SameLine();
        if (ImGui::Button(u8"先頭")) { time = 0; playing = rest = false; }
        ImGui::SameLine();
        ImGui::Checkbox(u8"基準姿勢",&rest);
        ImGui::SameLine();
        ImGui::BeginDisabled(rest || duration <= 0);
        ImGui::SetNextItemWidth(-90);
        if (ImGui::SliderFloat("##time",&time,0,duration,u8"%.2f 秒",ImGuiSliderFlags_AlwaysClamp)) playing = false;
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled(u8"/ %.2f 秒",duration);
        if (playing && !rest && duration > 0) time = std::fmod(time + ImGui::GetIO().DeltaTime,duration);
    }

    void skeleton(PoseOverlay& overlay, const Rig::Skeleton& rig, XMFLOAT4 rect,
        FXMMATRIX transform, float scale, bool interactive)
    {
        overlay.selected = rig.mapping[selected];
        snapshot(rig,scale,false,overlay.after);
        if (overlay.ghost) snapshot(rig,scale,true,overlay.before);
        std::vector<bool> marked(rig.nodes.size());
        for (int i = 0; i < Rig::count; ++i)
            if (source.valid(i) && target.valid(i)) marked[rig.mapping[i]] = true;
        if (overlay.draw(transform,rect,interactive,marked))
        {
            const int part = rig.part(overlay.selected);
            if (part >= 0)
            {
                selected = part;
                editSource = &rig == &source;
                missingOnly = false;
                scrollToSelection = true;
            }
        }
    }

    void render(AnimationModel& model, ToonShader& shader, PreviewGrid& grid, FXMMATRIX world, XMFLOAT4 rect)
    {
        const bool split = compare && clip;
        const float width = split ? rect.z*.5f : rect.z;
        XMFLOAT4 right{rect.x+rect.z-width,rect.y,width,rect.w};
        XMFLOAT4 left{rect.x,rect.y,width,rect.w};
        auto* context = Renderer::GetDeviceContext();
        D3D11_VIEWPORT original{};
        UINT count = 1;
        context->RSGetViewports(&count,&original);
        if (!count) return;
        PreviewCamera::setViewport(rect.x,rect.y,rect.z,rect.w);
        camera.handleMouse();
        const bool interactive = !camera.dragging() && PreviewCamera::mouseOverViewport();
        PreviewCamera::setViewport(right.x,right.y,width,rect.w);
        const auto view = camera.bind({0,0,0});
        const auto transform = world * view * PreviewCamera::projection();
        auto* draw = ImGui::GetBackgroundDrawList();
        const float scale = HeroineAnimationAssets::skeletonScale;
        if (split)
        {
            viewport(*context,original,left);
            grid.draw(.2f);
            float units = source.legLength() > 0 && target.legLength() > 0 ?
                scale*target.legLength()/source.legLength() : scale;
            skeleton(input,source,left,transform,units,interactive);
            draw->AddLine({right.x,right.y},{right.x,right.y+rect.w},IM_COL32(105,125,149,190));
        }
        viewport(*context,original,right);
        grid.draw(.2f);
        model.setMorph("",0);
        shader.bindSurface();
        if (output.ghost && !pose.empty())
        {
            model.applyBindPose();
            output.meshAvailable = ghost.draw(model,output.opacity);
        }
        model.applyLocalPose(pose);
        model.Draw();
        shader.drawOutline(model);
        if (output.bones || output.ghost) skeleton(output,target,right,transform,scale,interactive);
        context->RSSetViewports(1,&original);
    }
};

RigEditor::RigEditor() = default;
RigEditor::~RigEditor() = default;
void RigEditor::reset() { state.reset(); }

bool RigEditor::draw(AnimationModel& model, const std::string& path, ToonShader& shader,
    PreviewGrid& grid, DirectX::FXMMATRIX world)
{
    if (!state)
    {
        state = std::make_unique<State>();
        state->init(model,path);
    }
    auto& s = *state;
    const auto size = ImGui::GetIO().DisplaySize;
    if (size.x < 32 || size.y < 32) return true;
    const float bar = ImGui::GetFrameHeight() + 19;
    const float left = std::min(220.f,size.x*.18f), right = std::min(305.f,size.x*.25f);
    const float height = std::max(1.f,size.y-2*bar);
    ImGui::PushStyleColor(ImGuiCol_WindowBg,IM_COL32(24,29,37,255));
    ImGui::PushStyleColor(ImGuiCol_Header,IM_COL32(24,99,142,255));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab,IM_COL32(85,198,226,255));
    panel("##RigHeader",0,0,size.x,bar);
    const bool keep = s.header(path);
    ImGui::End();
    panel("##RigSkeleton",0,bar,left,height);
    s.tree();
    ImGui::End();
    panel("##RigDetails",size.x-right,bar,right,height);
    s.details();
    ImGui::End();
    panel("##RigPlayback",0,size.y-bar,size.x,bar);
    s.transport();
    ImGui::End();
    ImGui::PopStyleColor(3);

    s.source.sample(s.time,s.rest);
    if (s.rest || !Rig::transfer(s.source,s.target,s.settings,s.pose))
    {
        s.pose.clear();
        s.target.sample(0,true);
    }
    const float span = size.x-left-right;
    const bool split = s.compare && s.clip;
    auto* draw = ImGui::GetBackgroundDrawList();
    const auto caption = [&](float x, float width, const std::string& text) {
        draw->PushClipRect({x,bar},{x+width,bar+30});
        draw->AddText({x+10,bar+6},IM_COL32(177,213,235,255),text.c_str());
        draw->PopClipRect();
    };
    if (split) caption(left,span*.5f,u8"転送元   " + s.file);
    caption(left+(split ? span*.5f : 0),split ? span*.5f : span,u8"適用先   " + s.modelName);
    if (s.pose.empty() && !s.rest && s.clip)
        draw->AddText({left+10,bar+30},IM_COL32(255,184,80,255),u8"腰の対応を確認してください");
    s.render(model,shader,grid,world,{left,bar,span,height});
    return keep;
}

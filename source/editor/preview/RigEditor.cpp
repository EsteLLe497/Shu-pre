#include "framework/main.h"
#include "editor/preview/RigEditor.h"
#include "editor/preview/PartEditor.h"
#include "editor/preview/RigTree.h"
#include "editor/preview/PreviewCamera.h"
#include "editor/preview/PreviewGrid.h"
#include "editor/preview/PoseOverlay.h"
#include "editor/preview/PoseGhost.h"
#include "graphics/animation/animationModel.h"
#include "graphics/renderer.h"
#include "graphics/toon/ToonShader.h"
#include "heroine/HeroineAnimationAssets.h"
#include "animation/rig/RigProfile.h"
#include "animation/rig/MotionPath.h"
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
    RigTree commonTree, sourceTree, targetTree;
    Rig::Settings settings;
    Rig::Pose pose;
    Rig::MotionPath pathSamples;
    bool compareCorrection = false, simulateArmOffset = false;

    // Change only the reference axes in a temporary copy. The sampled motion stays intact.
    static void offsetArmRest(Rig::Skeleton& rig)
    {
        for (int part : {Rig::leftArm,Rig::leftElbow,Rig::rightArm,Rig::rightElbow})
        {
            if (!rig.valid(part)) continue;
            auto& rest = rig.nodes[rig.mapping[part]].rest;
            aiMatrix4x4 turn;
            aiMatrix4x4::RotationZ(XMConvertToRadians(part < Rig::rightArm ? 30.f : -30.f),turn);
            const auto rotated = turn * rest;
            rest.a1 = rotated.a1; rest.a2 = rotated.a2; rest.a3 = rotated.a3;
            rest.b1 = rotated.b1; rest.b2 = rotated.b2; rest.b3 = rotated.b3;
        }
    }
    bool showDirections = true;
    std::vector<JointPose> comparedJoints;
    Rig::Pose uncorrected;
    Rig::LimbError before, after;
    bool comparing() const { return compareCorrection && !editingParts && !rest && clip; }
    bool showPath = false, editingParts = false;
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
        sourceTree.reset();
        simulateArmOffset = false;
        target.detect();
        settings = {};
        profile = Rig::profilePath(source, target);
        file = fs::u8path(path).filename().u8string();
        time = 0;
        rest = dirty = saveFailed = false;
        playing = true;
        pathSamples.part = -1;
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
            (!editingParts && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S))) save();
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
        auto& hierarchy = rawTree ? (editSource ? sourceTree : targetTree) : commonTree;
        ImGui::PushID(rawTree ? (editSource ? "source" : "target") : "humanoid");
        hierarchy.draw(rig,editSource ? target : source,rawTree,!rawTree && missingOnly,selected,scrollToSelection);
        ImGui::PopID();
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
        ImGui::BeginDisabled(rest);
        ImGui::Checkbox(u8"補正前後を比較",&compareCorrection);
        ImGui::SetItemTooltip(u8"同じモデル・時刻で腕と脚の方向を比較。部位の追加演技は除外します");
        ImGui::EndDisabled();
        if (comparing())
        {
            ImGui::Checkbox(u8"腕と脚の方向を重ねる",&showDirections);
            ImGui::Checkbox(u8"検証用に腕の基準角を30°ずらす",&simulateArmOffset);
            ImGui::SetItemTooltip(u8"転送元の腕の基準軸だけを一時変更します。保存対象外です");
        }
        ImGui::BeginDisabled(comparing());
        dirty |= ImGui::Checkbox(u8"腕と脚の角度を補正",&settings.alignLimbs);
        ImGui::SetItemTooltip(u8"AポーズとTポーズの開きの差を補正します");
        ImGui::EndDisabled();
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
        ImGui::BeginDisabled(comparing());
        ImGui::Checkbox(u8"左右に並べる",&compare);
        ImGui::Checkbox(u8"適用先のボーン",&output.bones);
        ImGui::Checkbox(u8"軌跡",&showPath);
        ImGui::SetItemTooltip(u8"選択した関節の動きを等間隔で表示。線上をクリックしてその時刻を確認");
        if (showPath)
        {
            ImGui::SameLine();
            ImGui::TextColored(warning,"%s",Rig::slots[selected].label);
            if (rest) ImGui::TextDisabled(u8"基準姿勢を解除して表示");
            else if (!source.valid(selected) || !target.valid(selected)) ImGui::TextDisabled(u8"両側の対応が必要です");
        }
        ImGui::Checkbox(u8"ゴースト",&output.ghost);
        ImGui::SetItemTooltip(u8"適用先の基準姿勢をオレンジで重ねます");
        if (output.ghost)
        {
            ImGui::SetNextItemWidth(-58);
            ImGui::SliderFloat(u8"濃さ",&output.opacity,.05f,.9f,"%.2f",ImGuiSliderFlags_AlwaysClamp);
            if (!output.meshAvailable) ImGui::TextWrapped(u8"骨格で比較中");
        }
        ImGui::EndDisabled();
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

    bool drawPath(const Rig::MotionPath::Points& samples, XMFLOAT4 rect, FXMMATRIX transform,
        float scale, bool interactive)
    {
        if (!showPath || rest || pose.empty() || pathSamples.part != selected) return false;
        auto* draw = ImGui::GetBackgroundDrawList();
        draw->PushClipRect({rect.x,rect.y},{rect.x+rect.z,rect.y+rect.w});
        const auto mouse = ImGui::GetMousePos();
        const bool hover = interactive && !ImGui::GetIO().KeyAlt &&
            mouse.x >= rect.x && mouse.x < rect.x+rect.z && mouse.y >= rect.y && mouse.y < rect.y+rect.w;
        int nearest = -1;
        float distance = 64;
        ImVec2 previous{}, hit{};
        bool connected = false;
        for (int i = 0; i <= Rig::MotionPath::intervals; ++i)
        {
            const auto v = samples[i] * scale;
            const auto clipPoint = XMVector4Transform(XMVectorSet(v.x,v.y,v.z,1),transform);
            const float w = XMVectorGetW(clipPoint);
            const float z = XMVectorGetZ(clipPoint);
            if (!(w > .0001f && z >= 0 && z <= w)) { connected = false; continue; }
            const ImVec2 point{rect.x + (.5f + .5f*XMVectorGetX(clipPoint)/w)*rect.z,
                rect.y + (.5f - .5f*XMVectorGetY(clipPoint)/w)*rect.w};
            const float seconds = static_cast<float>(source.duration*i/Rig::MotionPath::intervals);
            const auto color = seconds <= time ? IM_COL32(255,185,67,255) : IM_COL32(132,189,255,195);
            if (connected) draw->AddLine(previous,point,color,2.5f);
            if (i % 5 == 0) draw->AddCircleFilled(point,3.5f,color);
            const float dx = mouse.x-point.x, dy = mouse.y-point.y;
            const float d = dx*dx+dy*dy;
            if (hover && d < distance)
            {
                nearest = i;
                hit = point;
                distance = d;
            }
            connected = true;
            previous = point;
        }
        if (nearest >= 0) draw->AddCircle(hit,7,IM_COL32_WHITE,0,2);
        draw->PopClipRect();
        if (nearest < 0) return false;
        const float seconds = static_cast<float>(source.duration*nearest/Rig::MotionPath::intervals);
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetTooltip(u8"%s   %.2f 秒   クリックで移動",Rig::slots[selected].label,seconds);
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) { playing = false; time = seconds; }
        return true;
    }

    void skeleton(PoseOverlay& overlay, const Rig::Skeleton& rig, XMFLOAT4 rect,
        FXMMATRIX transform, float scale, bool interactive)
    {
        overlay.selected = rig.mapping[selected];
        if (&overlay == &input || overlay.after.size() != rig.nodes.size()) snapshot(rig,scale,false,overlay.after);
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

    void drawDirections(XMFLOAT4 area, FXMMATRIX transform, ImU32 color) const
    {
        if (comparedJoints.size() != target.nodes.size()) return;
        auto* draw = ImGui::GetBackgroundDrawList();
        draw->PushClipRect({area.x,area.y},{area.x+area.z,area.y+area.w});
        for (int root : {Rig::leftArm,Rig::rightArm,Rig::leftThigh,Rig::rightThigh})
        {
            ImVec2 previous{};
            for (int i = root; i <= root+2; ++i)
            {
                if (!target.valid(i) || !source.valid(i)) break;
                const auto& joint = comparedJoints[target.mapping[i]];
                const auto clipPos = XMVector4Transform(XMVectorSet(joint.x,joint.y,joint.z,1),transform);
                const float w = XMVectorGetW(clipPos);
                if (w <= 0 || XMVectorGetZ(clipPos) < 0) break;
                const ImVec2 point{area.x+(.5f+.5f*XMVectorGetX(clipPos)/w)*area.z,
                    area.y+(.5f-.5f*XMVectorGetY(clipPos)/w)*area.w};
                if (i != root)
                {
                    draw->AddLine(previous,point,IM_COL32(12,18,28,210),5);
                    draw->AddLine(previous,point,color,2.5f);
                }
                draw->AddCircleFilled(point,4,color);
                previous = point;
            }
        }
        draw->PopClipRect();
    }

    void render(AnimationModel& model, ToonShader& shader, PreviewGrid& grid, PartEditor& parts, FXMMATRIX world, XMFLOAT4 rect)
    {
        const bool split = comparing() || (compare && clip);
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
        if (comparing() && !pose.empty())
        {
            parts.update(model,world * view,false);
            model.setMorph("",0);
            model.setOverlayMorph("",0);
            const auto drawResult = [&](XMFLOAT4 area, const Rig::Pose& sample, Rig::LimbError error, ImU32 color) {
                viewport(*context,original,area);
                grid.draw(.2f);
                shader.bindSurface();
                model.applyLocalPose(sample);
                if (showDirections) model.captureJoints(comparedJoints);
                model.Draw();
                shader.drawOutline(model);
                if (showDirections) drawDirections(area,transform,color);
                char label[128];
                if (error.segments)
                    std::snprintf(label,sizeof(label),u8"平均方向誤差   %.2f°   (%d)",error.degrees,error.segments);
                else std::snprintf(label,sizeof(label),u8"計測できる腕・脚がありません");
                draw->AddText({area.x+10,area.y+30},color,label);
                if (simulateArmOffset)
                    draw->AddText({area.x+10,area.y+52},IM_COL32(255,205,110,255),u8"模擬テスト  /  腕の基準角差 30°");
                draw->AddRectFilled({area.x,area.y},{area.x+area.z,area.y+3},color);
            };
            drawResult(left,uncorrected,before,IM_COL32(255,165,85,255));
            drawResult(right,pose,after,IM_COL32(62,232,199,255));
            context->RSSetViewports(1,&original);
            return;
        }
        if (split)
        {
            viewport(*context,original,left);
            grid.draw(.2f);
            float units = source.legLength() > 0 && target.legLength() > 0 ?
                scale*target.legLength()/source.legLength() : scale;
            const bool hoveringPath = drawPath(pathSamples.source,left,transform,units,interactive);
            skeleton(input,source,left,transform,units,interactive && !hoveringPath);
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
        parts.update(model,world * view,editingParts);
        model.applyLocalPose(pose,[&](AnimationModel& posed) {
            if (!pose.empty())
            {
                parts.applyBody(posed);
                parts.applySway(posed, _stricmp(file.c_str(),"Sitting.fbx") == 0 ? 1.f : 0.f, true);
            }
            if (!editingParts && (output.bones || output.ghost))
            {
                posed.captureJoints(output.after);
                if (output.after.size() == target.nodes.size())
                    for (int i = 0; i < static_cast<int>(output.after.size()); ++i)
                        output.after[i].weighted = target.part(i) >= 0;
            }
        });
        if (parts.showingMask()) shader.bindSurface(true);
        model.Draw();
        shader.drawOutline(model);
        if (editingParts) parts.interact(model,transform,right,interactive);
        else
        {
            const bool hoveringPath = drawPath(pathSamples.target,right,transform,scale,interactive);
            if (output.bones || output.ghost) skeleton(output,target,right,transform,scale,interactive && !hoveringPath);
        }
        context->RSSetViewports(1,&original);
    }
};

RigEditor::RigEditor() = default;
RigEditor::~RigEditor() = default;
void RigEditor::reset() { state.reset(); }

bool RigEditor::draw(AnimationModel& model, const std::string& path, ToonShader& shader,
    PreviewGrid& grid, PartEditor& parts, DirectX::FXMMATRIX world)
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
    if (ImGui::RadioButton(u8"転送",!s.editingParts)) s.editingParts = false;
    ImGui::SameLine();
    if (ImGui::RadioButton(u8"部位",s.editingParts)) s.editingParts = true;
    if (parts.hasSkirt())
    {
        ImGui::SameLine();
        ImGui::BeginDisabled(s.dirty);
        if (ImGui::Button(u8"着座テスト"))
        {
            s.open(s.motionPath(path,"Sitting"));
            if (_stricmp(s.file.c_str(),"Sitting.fbx") == 0)
            {
                s.editingParts = true;
                s.compare = false;
                s.compareCorrection = false;
                s.output.ghost = false;
                s.camera.reset();
                s.camera.distance = 2.1f;
                s.camera.lookHeight = .70f;
                s.camera.yaw = .45f;
                parts.trySitting();
            }
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip(u8"Sitting を開き、布と脚・座面の判定を表示します");
    }
    ImGui::Separator();
    if (s.editingParts)
    {
        parts.draw();
        if (!ImGui::GetIO().WantTextInput)
        {
            if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S)) parts.save();
            if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z)) parts.undo(false);
            if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y)) parts.undo(true);
        }
    }
    else s.details();
    ImGui::End();
    panel("##RigPlayback",0,size.y-bar,size.x,bar);
    s.transport();
    ImGui::End();
    ImGui::PopStyleColor(3);

    s.source.sample(s.time,s.rest);
    Rig::Skeleton testSource;
    const bool simulated = s.comparing() && s.simulateArmOffset;
    if (simulated)
    {
        testSource = s.source;
        s.offsetArmRest(testSource);
    }
    const auto& reference = simulated ? testSource : s.source;
    auto options = s.settings;
    if (s.comparing())
    {
        options.alignLimbs = false;
        Rig::transfer(reference,s.target,options,s.uncorrected);
        s.before = Rig::measureLimbs(reference,s.target);
        options.alignLimbs = true;
    }
    if (s.rest || !Rig::transfer(reference,s.target,options,s.pose))
    {
        s.pose.clear();
        s.target.sample(0,true);
    }
    if (s.comparing()) s.after = Rig::measureLimbs(reference,s.target);
    if (s.settings.inPlace) Rig::centerHorizontal(s.source);
    const float span = size.x-left-right;
    const bool split = s.comparing() || (s.compare && s.clip);
    auto* draw = ImGui::GetBackgroundDrawList();
    const auto caption = [&](float x, float width, const std::string& text) {
        draw->PushClipRect({x,bar},{x+width,bar+30});
        draw->AddText({x+10,bar+6},IM_COL32(177,213,235,255),text.c_str());
        draw->PopClipRect();
    };
    if (split) caption(left,span*.5f,s.comparing() ? u8"補正前   OFF" : u8"転送元   " + s.file);
    caption(left+(split ? span*.5f : 0),split ? span*.5f : span,s.comparing() ? u8"補正後   ON" : u8"適用先   " + s.modelName);
    if (s.pose.empty() && !s.rest && s.clip)
        draw->AddText({left+10,bar+30},IM_COL32(255,184,80,255),u8"腰の対応を確認してください");
    if (!s.comparing() && s.showPath && !s.rest && !s.pose.empty())
        s.pathSamples.update(s.source,s.target,s.settings,s.selected);
    s.render(model,shader,grid,parts,world,{left,bar,span,height});
    return keep;
}

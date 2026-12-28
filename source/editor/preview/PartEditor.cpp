#include "framework/main.h"
#include "editor/preview/PartEditor.h"
#include "editor/preview/MaskBrush.h"
#include "heroine/HeroineSkirt.h"
#include "graphics/animation/animationModel.h"
#include "imgui/imgui.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>

namespace
{
    constexpr const char* labels[] = {u8"顔",u8"体",u8"髪",u8"衣装",u8"対象外"};

    // Face, body, hair, clothes and unassigned vertices. Also used for the tool legend.
    constexpr ImU32 maskColors[] = {
        IM_COL32(255,65,83,255), IM_COL32(45,229,161,255), IM_COL32(255,215,35,255),
        IM_COL32(55,142,255,255), IM_COL32(43,48,59,255)
    };

    DirectX::XMFLOAT3 heatColor(int percent)
    {
        const float t = percent * .01f;
        return {std::clamp(4*t-2,0.f,1.f), std::min(1.f,4*std::min(t,1-t)),
            std::clamp(2-4*t,0.f,1.f)};
    }

    int classify(std::string name)
    {
        for (auto& c : name)
            if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        const auto has = [&](const char* token) { return name.find(token) != name.npos; };
        if (has("hair")) return PartEditor::Hair;
        if (has("cloth") || has("skirt") || has("dress") || has("shoes")) return PartEditor::Clothes;
        if (has("face") || has("eye") || has("mouth")) return PartEditor::Face;
        if (has("body") || has("skin")) return PartEditor::Body;
        return PartEditor::Count;
    }
}

void PartEditor::bind(AnimationModel& model, const std::string& modelPath, HeroineSkirt& skirt)
{
    sittingCorrection = &skirt;
    cloth.bind(*model.skeletonScene());
    showColliders = false;
    defaults = {};
    materials.clear();
    dragging = strokeRecorded = false;
    tool = Pick;
    weightMode = bypassWeights = false;
    offsets = {0};
    topology = 14695981039346656037ULL;
    expressions = model.morphNames();
    hem.clear();
    spine.clear();
    elapsed = phase = 0;
    paused = highlight = false;
    hair.bind(model);
    aiMatrix4x4 transform;
    for (const char* bone : {"J_Bip_C_Spine","mixamorig:Spine","Spine"})
        if (model.boneModelTransform(bone,transform)) { spine = bone; break; }

    for (const char* side : {"L","R"})
        for (const char* sector : {"Front","Side","Back"})
            for (int segment : {1,2})
            {
                const auto name = std::string("J_Sec_")+side+"_Skirt"+sector+std::to_string(segment)+"_01";
                if (model.boneModelTransform(name.c_str(),transform))
                    hem.push_back({name,static_cast<int>(hem.size()/2),segment == 2});
            }

    // Material names separate back hair from the body even when their mesh names match.
    const auto& scene = *model.skeletonScene();
    for (unsigned i = 0; i < scene.mNumMeshes; ++i)
    {
        const auto& mesh = *scene.mMeshes[i];
        offsets.push_back(offsets.back()+mesh.mNumVertices);
        // Only restore painted vertices when the imported mesh layout still matches.
        auto hash = [&](unsigned value) { topology = (topology ^ value)*1099511628211ULL; };
        hash(mesh.mNumVertices);
        for (unsigned j = 0; j < mesh.mNumFaces; ++j)
            for (unsigned k = 0; k < mesh.mFaces[j].mNumIndices; ++k) hash(mesh.mFaces[j].mIndices[k]);
        aiString material;
        scene.mMaterials[mesh.mMaterialIndex]->Get(AI_MATKEY_NAME,material);
        const std::string name = std::string(material.C_Str())+" / "+mesh.mName.C_Str();
        materials.push_back(name);
        defaults.groups.push_back(classify(name));
    }
    defaults.influence.assign(offsets.back(),100);
    skirtVertex.assign(offsets.back(),false);
    for (const auto& point : cloth.points)
        skirtVertex[offsets[cloth.mesh]+point.vertex] = true;
    defaults.paint.assign(offsets.back(),-1);
    data = defaults;
    history.reset();
    message.clear();
    unsigned int key = 2166136261u;
    for (unsigned char c : modelPath) key = (key ^ c) * 16777619u;
    path = ".preview-local/" + std::filesystem::u8path(modelPath).filename().u8string() +
        "-" + std::to_string(key) + ".parts.cfg";
    std::error_code ec;
    if (std::filesystem::exists(std::filesystem::u8path(path),ec)) load();
}

bool PartEditor::Settings::valid() const
{
    if (!cloth.valid() || !wind.valid() || !(weight >= 0 && weight <= 1 && std::abs(lean) <= 15 &&
        std::abs(twist) <= 25 && breath >= 0 && breath <= 4 && sway >= 0 && sway <= 8 &&
        speed >= .1f && speed <= 3 && delay >= 0 && delay <= .5f)) return false;
    for (const auto& color : tint)
        for (float c : color) if (!(c >= 0 && c <= 1)) return false;
    for (int id : groups) if (id < 0 || id > Count) return false;
    return true;
}

bool PartEditor::save()
{
    message = u8"部位設定を保存できませんでした";
    if (path.empty() || !data.valid()) return false;
    const auto file = std::filesystem::u8path(path);
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(),error);
    if (error) return false;
    wchar_t temp[MAX_PATH]{};
    if (!GetTempFileNameW(file.parent_path().c_str(), L"prt", 0, temp)) return false;
    std::ofstream out(temp);
    out.imbue(std::locale::classic());
    const auto& w = data.wind;
    out << std::setprecision(9) << "parts 4\n" << std::quoted(data.expression) << ' ' << data.weight << '\n'
        << data.lean << ' ' << data.twist << ' ' << data.breath << '\n'
        << w.enabled << ' ' << w.strength << ' ' << w.direction << ' ' << w.frequency << ' '
        << w.gust << ' ' << w.tipMotion << ' ' << w.tipDelay << '\n'
        << data.sway << ' ' << data.speed << ' ' << data.delay << '\n';
    const auto& c = data.cloth;
    out << c.enabled << ' ' << c.gravity << ' ' << c.wind << ' ' << c.damping << ' ' << c.softness << ' '
        << c.thighRadius << ' ' << c.shinRadius << ' ' << c.seatHeight << ' ' << c.seatDepth << '\n';
    for (const auto& c : data.tint) out << c[0] << ' ' << c[1] << ' ' << c[2] << '\n';
    for (size_t i = 0; i < materials.size(); ++i)
        out << data.groups[i] << ' ' << std::quoted(materials[i]) << '\n';
    out << topology << ' ' << data.paint.size() << '\n';
    for (size_t i = 0; i < data.paint.size(); ++i)
        if (data.paint[i] >= 0 || data.influence[i] != 100)
            out << i << ' ' << int(data.paint[i]) << ' ' << int(data.influence[i]) << '\n';
    out.close();
    if (!out || !MoveFileExW(temp,file.c_str(),MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    {
        std::error_code ec;
        std::filesystem::remove(temp,ec);
        return false;
    }
    history.markSaved();
    message = u8"このモデルの部位設定を保存しました";
    return true;
}

bool PartEditor::load()
{
    message = u8"未保存、またはモデルと設定が一致しません";
    std::ifstream in(std::filesystem::u8path(path));
    in.imbue(std::locale::classic());
    Settings next = defaults;
    auto& w = next.wind;
    std::string tag;
    int version;
    if (!(in >> tag >> version) || tag != "parts" || (version < 1 || version > 4)) return false;
    in >> std::quoted(next.expression) >> next.weight >> next.lean >> next.twist >> next.breath
       >> w.enabled >> w.strength >> w.direction >> w.frequency >> w.gust >> w.tipMotion >> w.tipDelay
       >> next.sway >> next.speed >> next.delay;
    if (version >= 4)
    {
        auto& c = next.cloth;
        in >> c.enabled >> c.gravity >> c.wind >> c.damping >> c.softness
           >> c.thighRadius >> c.shinRadius >> c.seatHeight >> c.seatDepth;
    }
    if (!next.expression.empty() &&
        std::find(expressions.begin(),expressions.end(),next.expression) == expressions.end()) return false;
    for (auto& c : next.tint) in >> c[0] >> c[1] >> c[2];
    for (size_t i = 0; i < materials.size(); ++i)
        if (!(in >> next.groups[i] >> std::quoted(tag)) || tag != materials[i]) return false;
    if (version >= 2)
    {
        unsigned long long hash;
        size_t size;
        if (!(in >> hash >> size) || hash != topology || size != next.paint.size()) return false;
        while (in >> std::ws && !in.eof())
        {
            size_t index;
            int id, percent = 100;
            if (!(in >> index >> id) || index >= size || id < (version >= 3 ? -1 : 0) || id > Count ||
                next.paint[index] != -1 || next.influence[index] != 100) return false;
            if (version >= 3 && (!(in >> percent) || percent < 0 || percent > 100)) return false;
            next.influence[index] = static_cast<unsigned char>(percent);
            next.paint[index] = static_cast<signed char>(id);
        }
        if (in.bad() || !in.eof()) return false;
    }
    else if (!in || (in >> tag) || !in.eof()) return false;
    if (!next.valid()) return false;
    cloth.reset();
    data = std::move(next);
    history.reset();
    message = u8"部位設定を読み込みました";
    return true;
}

void PartEditor::update(AnimationModel& model, DirectX::FXMMATRIX modelView, bool editing)
{
    const float dt = paused || !ImGui::GetCurrentContext() ? 0 : std::clamp(ImGui::GetIO().DeltaTime,0.f,.1f);
    clothTime = dt;
    elapsed += dt;
    phase += dt * data.speed;
    const auto right = XMVector3TransformNormal(XMVectorSet(1,0,0,0),XMMatrixInverse(nullptr,modelView));
    hair.setDirectionReference(XMConvertToDegrees(atan2f(-XMVectorGetZ(right),XMVectorGetX(right))));
    hair.settings = data.wind;
    hair.update(dt);
    model.setOverlayMorph(data.expression,data.weight);

    if (!editing) dragging = strokeRecorded = bypassWeights = false;
    checking = editing && (highlight || tool != Pick);
    std::array<XMFLOAT3,Count+1> palette{};
    for (int i = 0; i <= Count; ++i)
    {
        const auto& c = data.tint[i < Count ? i : Body];
        if (checking)
        {
            const auto color = ImGui::ColorConvertU32ToFloat4(maskColors[i]);
            const float gain = (i == region || i == Count) ? 1.f : .48f;
            palette[i] = {color.x * gain,color.y * gain,color.z * gain};
        }
        else if (i == Count) palette[i] = {1,1,1};
        else palette[i] = {c[0],c[1],c[2]};
    }

    auto& tint = model.vertexTint();
    tint.resize(data.groups.size());
    for (unsigned m = 0; m < tint.size(); ++m)
    {
        tint[m].resize(offsets[m+1]-offsets[m]);
        for (unsigned v = 0; v < tint[m].size(); ++v)
        {
            const int id = group(m,v);
            const unsigned index = offsets[m]+v;
            const bool skirtOnly = data.cloth.enabled && region == Clothes;
            const bool selected = id == region && (!skirtOnly || skirtVertex[index]);
            tint[m][v] = palette[id];
            if (checking && weightMode)
                tint[m][v] = selected ? heatColor(data.influence[index]) : XMFLOAT3{.16f,.19f,.24f};
        }
    }
}

void PartEditor::applyBody(AnimationModel& model) const
{
    if (!spine.empty() && (data.lean || data.twist || data.breath))
    {
        const float angle = data.lean + data.breath * static_cast<float>(std::sin(elapsed * 1.65));
        aiMatrix4x4 turn, lean;
        aiMatrix4x4::RotationY(XMConvertToRadians(data.twist),turn);
        aiMatrix4x4::RotationX(XMConvertToRadians(angle),lean);
        model.rotateBoneModelSpace(spine.c_str(),turn*lean);
    }
}

void PartEditor::applySway(AnimationModel& model, float seated, bool rigPreview)
{
    const bool simulate = data.cloth.enabled && hasSkirt();
    if (rigPreview && sittingCorrection) sittingCorrection->apply(model,seated);
    if (!bypassWeights && (overrideHair() || data.sway > 0) &&
        std::any_of(data.influence.begin(),data.influence.end(),[](unsigned char w){ return w < 100; }))
        model.captureMotionBase(data.influence);
    if (overrideHair()) hair.apply(model);

    if (simulate)
    {
        prepareCloth(model,seated);
        return;
    }

    // Fade secondary motion out as the authored sitting correction takes over.
    const float amount = data.sway * (1-std::clamp(seated,0.f,1.f));
    if (amount <= 0) return;
    for (const auto& bone : hem)
    {
        const double wave = XM_2PI * (phase - (bone.tip ? data.delay : 0)) + bone.sector * .28;
        const float angle = amount * (bone.tip ? .72f : .28f) * static_cast<float>(std::sin(wave));
        aiMatrix4x4 rotation;
        aiMatrix4x4::RotationZ(XMConvertToRadians(angle),rotation);
        model.rotateBoneModelSpace(bone.name.c_str(),rotation);
    }
}

bool PartEditor::drawParameters()
{
    bool changed = false;
    constexpr auto clamp = ImGuiSliderFlags_AlwaysClamp;
    auto slider = [&](const char* name,float& value,float low,float high,const char* format) {
        ImGui::SetNextItemWidth(-105);
        changed |= ImGui::SliderFloat(name,&value,low,high,format,clamp);
    };
    switch (region)
    {
    case Face:
        ImGui::SetNextItemWidth(-60);
        if (ImGui::BeginCombo(u8"表情",data.expression.empty() ? u8"なし" : data.expression.c_str()))
        {
            if (ImGui::Selectable(u8"なし",data.expression.empty()))
            {
                data.expression.clear();
                data.weight = 0;
                changed = true;
            }
            for (const auto& name : expressions)
                if (ImGui::Selectable(name.c_str(),name == data.expression))
                {
                    data.expression = name;
                    if (data.weight == 0) data.weight = .6f;
                    changed = true;
                }
            ImGui::EndCombo();
        }
        if (expressions.empty()) ImGui::TextDisabled(u8"表情モーフなし");
        ImGui::BeginDisabled(data.expression.empty());
        slider(u8"表情の強さ",data.weight,0,1,"%.2f");
        ImGui::EndDisabled();
        break;
    case Body:
        if (spine.empty()) ImGui::TextDisabled(u8"背骨のボーンなし");
        ImGui::BeginDisabled(spine.empty());
        slider(u8"前後の傾き",data.lean,-15,15,u8"%.1f°");
        slider(u8"ひねり",data.twist,-25,25,u8"%.1f°");
        slider(u8"呼吸の振幅",data.breath,0,4,u8"%.1f°");
        ImGui::EndDisabled();
        break;
    case Hair:
    {
        auto& w = data.wind;
        if (!hair.boneCount()) ImGui::TextDisabled(u8"対応する髪ボーンなし");
        ImGui::BeginDisabled(!hair.boneCount());
        changed |= ImGui::Checkbox(u8"モデル専用の風",&w.enabled);
        ImGui::SetItemTooltip(u8"オフで通常の髪設定に戻ります。無風にするには強さを 0 にします");
        ImGui::BeginDisabled(!w.enabled);
        slider(u8"揺れの強さ",w.strength,0,24,u8"%.1f°");
        slider(u8"風向き",w.direction,-180,180,u8"%.0f°");
        ImGui::SetItemTooltip(u8"画面右が 0°、左が 180°");
        slider(u8"速さ",w.frequency,.1f,3,"%.2f Hz");
        slider(u8"風のムラ",w.gust,0,1,"%.2f");
        slider(u8"毛先の振幅",w.tipMotion,0,1,"%.2f");
        slider(u8"毛先の遅れ",w.tipDelay,0,.55f,u8"%.2f 周期");
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        break;
    }
    case Clothes:
        changed |= drawClothSettings();
        if (data.cloth.enabled) break;
        if (hem.empty()) ImGui::TextDisabled(u8"対応する裾ボーンなし");
        ImGui::BeginDisabled(hem.empty());
        slider(u8"裾の揺れ",data.sway,0,8,u8"%.1f°");
        slider(u8"速さ",data.speed,.1f,3,"%.2f Hz");
        slider(u8"裾の遅れ",data.delay,0,.5f,u8"%.2f 周期");
        ImGui::EndDisabled();
        ImGui::TextWrapped(u8"Sitting では裾の揺れを止めます。");
        break;
    default: break;
    }
    return changed;
}

void PartEditor::undo(bool redo)
{
    dragging = strokeRecorded = false;
    if (history.step(data,redo)) { cloth.reset(); message.clear(); }
}

void PartEditor::draw()
{
    ImGui::PushID("partMask");
    const float width = (ImGui::GetContentRegionAvail().x-3*ImGui::GetStyle().ItemSpacing.x)/4;
    for (int i = 0; i < Count; ++i)
    {
        if (i) ImGui::SameLine();
        if (i == region)
        {
            ImGui::PushStyleColor(ImGuiCol_Button,maskColors[i]);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered,maskColors[i]);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,maskColors[i]);
            ImGui::PushStyleColor(ImGuiCol_Text,IM_COL32(8,13,22,255));
        }
        const bool clicked = ImGui::Button(labels[i],{width,0});
        if (i == region) ImGui::PopStyleColor(4);
        const auto lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddRectFilled({lo.x,hi.y-3},hi,maskColors[i]);
        if (clicked)
        {
            region = static_cast<Region>(i);
            if (weightMode && i != Hair && i != Clothes)
            {
                tool = Pick;
                weightMode = bypassWeights = false;
            }
        }
    }
    if (region == Hair || region == Clothes)
    {
        if (ImGui::Checkbox(u8"揺れウェイト",&weightMode))
        {
            tool = weightMode ? Paint : Pick;
            bypassWeights = highlight = false;
        }
        ImGui::SetItemTooltip(u8"髪の専用風・裾の揺れに適用。元のモーションは残します");
    }
    if (weightMode) drawWeights();
    else drawBrush();
    bool showMask = highlight || tool != Pick;
    ImGui::BeginDisabled(tool != Pick);
    if (ImGui::Checkbox(weightMode ? u8"分布表示" : u8"マスク確認",&showMask)) highlight = showMask;
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip(weightMode ? u8"青は固定、赤は揺れ100%。ブラシ使用中は常に有効です" : u8"部位別に色分けし、選択部位を明るく表示します。ブラシ使用中は常に有効です");
    ImGui::SameLine();
    ImGui::Checkbox(u8"揺れ停止",&paused);
    ImGui::SetItemTooltip(u8"部位設定の風・呼吸・裾・布の時間を止めます");
    ImGui::SeparatorText(labels[region]);

    const auto before = data;
    ImGui::PushID(static_cast<int>(region));
    bool changed = drawParameters();
    ImGui::SetNextItemWidth(-80);
    changed |= ImGui::ColorEdit3(u8"色調",data.tint[region].data(),ImGuiColorEditFlags_NoInputs);
    ImGui::SameLine();
    if (ImGui::SmallButton(u8"初期値"))
    {
        data.tint[region].fill(1);
        if (region == Hair) data.wind = defaults.wind;
        if (region == Clothes) { data.cloth = {}; cloth.reset(); data.sway = 0; data.speed = 1; data.delay = .2f; }
        if (region == Body) data.lean = data.twist = data.breath = 0;
        if (region == Face) { data.expression.clear(); data.weight = 0; }
        changed = true;
    }
    ImGui::PopID();
    if (ImGui::TreeNode(u8"材質の割り当て"))
    {
        ImGui::TextWrapped(u8"色と強調表示の範囲を変更します。動きには各部位のボーンとモーフを使います。");
        for (size_t i = 0; i < materials.size(); ++i)
        {
            ImGui::PushID(static_cast<int>(i));
            ImGui::SetNextItemWidth(90);
            changed |= ImGui::Combo("##mask",&data.groups[i],labels,Count+1);
            ImGui::SameLine();
            ImGui::TextUnformatted(materials[i].c_str());
            ImGui::SetItemTooltip("%s",materials[i].c_str());
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
    if (changed)
    {
        history.record(before,ImGui::IsAnyItemActive());
        message.clear();
    }
    if (!ImGui::IsAnyItemActive()) history.finish();
    ImGui::Separator();
    if (ImGui::Button(history.changed() ? u8"部位を保存 *" : u8"部位を保存")) save();
    ImGui::SetItemTooltip("%s",path.c_str());
    ImGui::SameLine();
    if (ImGui::Button(u8"再読込")) load();
    ImGui::SameLine();
    ImGui::BeginDisabled(!canUndo());
    if (ImGui::Button(u8"戻す")) undo(false);
    ImGui::EndDisabled();
    if (!message.empty()) ImGui::TextWrapped("%s",message.c_str());
    ImGui::PopID();
}

int PartEditor::group(unsigned mesh,unsigned vertex) const
{
    const int id = data.paint[offsets[mesh]+vertex];
    return id < 0 ? data.groups[mesh] : id;
}

void PartEditor::drawWeights()
{
    if ((region == Hair && !overrideHair()) || (region == Clothes && !data.sway && !data.cloth.enabled))
        ImGui::TextColored({1,.74f,.3f,1}, "%s",region == Hair ? u8"下の「モデル専用の風」をオン" : u8"下の「裾の揺れ」を上げてください");
    if (ImGui::RadioButton(u8"ペイント",tool == Paint)) { tool = Paint; bypassWeights = false; }
    ImGui::SameLine();
    if (ImGui::RadioButton(u8"動作確認",tool == Pick)) { tool = Pick; highlight = false; }
    if (tool == Pick)
    {
        int count = 0;
        for (unsigned m = 0; m < data.groups.size(); ++m)
        {
            for (unsigned i = offsets[m]; i < offsets[m+1]; ++i)
            {
                if (data.cloth.enabled && region == Clothes && !skirtVertex[i]) continue;
                if (group(m,i-offsets[m]) == region && data.influence[i] < 100) ++count;
            }
        }
        ImGui::Text(u8"揺れを制限した頂点  %d",count);
        ImGui::Checkbox(u8"比較用に全頂点を100%にする",&bypassWeights);
        ImGui::SetItemTooltip(u8"保存したウェイトは変わりません。分布表示は編集値です");
        return;
    }
    ImGui::SetNextItemWidth(-72);
    ImGui::SliderInt(u8"影響度",&brushWeight,0,100,"%d%%",ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetItemTooltip(u8"左ドラッグで設定。Shift を押しながら塗ると100%に戻ります");
    ImGui::SetNextItemWidth(-72);
    ImGui::SliderFloat(u8"半径",&radius,3,90,"%.0f px",ImGuiSliderFlags_AlwaysClamp);
    const auto color = [](int v) {
        const auto c = heatColor(v);
        return ImGui::ColorConvertFloat4ToU32({c.x,c.y,c.z,1});
    };
    const auto pos = ImGui::GetCursorScreenPos();
    const float step = ImGui::GetContentRegionAvail().x/4;
    for (int i = 0; i < 4; ++i)
    {
        const auto a = color(i*25), b = color((i+1)*25);
        ImGui::GetWindowDrawList()->AddRectFilledMultiColor({pos.x+i*step,pos.y},
            {pos.x+(i+1)*step,pos.y+6},a,b,b,a);
    }
    ImGui::Dummy({0,6});
    ImGui::TextUnformatted(u8"固定 0%"); ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX()+std::max(0.f,ImGui::GetContentRegionAvail().x-88));
    ImGui::TextUnformatted(u8"揺れ 100%");
}

void PartEditor::drawBrush()
{
    constexpr const char* tools[] = {u8"選択",u8"塗る",u8"消す",u8"復元"};
    constexpr const char* tips[] = {
        u8"モデルを左クリックして部位を選択",
        u8"左ドラッグで選択した部位の色マスクに追加",
        u8"選択した部位から外します。Shift を押しながら塗っても消せます",
        u8"ブラシで変更した範囲を元の材質の割り当てに戻します"
    };
    const float width = (ImGui::GetContentRegionAvail().x-3*ImGui::GetStyle().ItemSpacing.x)/4;
    for (int i = 0; i < 4; ++i)
    {
        if (i) ImGui::SameLine();
        if (ImGui::Selectable(tools[i],tool == i,0,{width,ImGui::GetFrameHeight()}))
        {
            tool = static_cast<Tool>(i);
            dragging = strokeRecorded = false;
        }
        ImGui::SetItemTooltip("%s",tips[i]);
    }
    if (tool != Pick)
    {
        ImGui::SetNextItemWidth(-72);
        ImGui::SliderFloat(u8"半径",&radius,3,90,"%.0f px",ImGuiSliderFlags_AlwaysClamp);
        if (ImGui::SmallButton(u8"全てのペイントを戻す"))
        {
            history.record(data,false);
            std::fill(data.paint.begin(),data.paint.end(),-1);
            message.clear();
        }
        ImGui::SetItemTooltip(u8"全ての部位のペイントを解除。Ctrl+Z で取り消せます");
    }
}

void PartEditor::interact(const AnimationModel& model, DirectX::FXMMATRIX transform,
    DirectX::XMFLOAT4 viewport, bool interactive)
{
    const auto& io = ImGui::GetIO();
    if (showColliders && data.cloth.enabled && region == Clothes) drawColliders(transform,viewport);
    const auto cursor = io.MousePos;
    const ImVec2 lo{viewport.x,viewport.y}, hi{lo.x+viewport.z,lo.y+viewport.w};
    const bool inside = interactive && !io.KeyAlt && cursor.x >= lo.x && cursor.x < hi.x &&
        cursor.y >= lo.y && cursor.y < hi.y;
    if (!inside || !ImGui::IsMouseDown(ImGuiMouseButton_Left)) dragging = strokeRecorded = false;
    if (!inside) return;

    const Tool active = tool == Paint && io.KeyShift ? Erase : tool;
    if (active != Pick)
    {
        auto* draw = ImGui::GetForegroundDrawList();
        draw->PushClipRect(lo,hi);
        const auto color = active == Erase ? IM_COL32(255,105,91,255) :
            active == Restore ? IM_COL32(255,206,92,255) : maskColors[region];
        draw->AddCircle(cursor,radius,IM_COL32(10,15,23,220),0,3);
        draw->AddCircle(cursor,radius,color,0,1.5f);
        draw->AddCircleFilled(cursor,2,color);
        draw->PopClipRect();
    }
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
        dragging = active != Pick;
        strokeRecorded = false;
        last = {std::round(cursor.x),std::round(cursor.y)};
    }
    else if (!dragging) return;

    const float x = std::round(cursor.x), y = std::round(cursor.y);
    if (std::abs(x-last.x) > 256 || std::abs(y-last.y) > 256) last = {x,y};
    MaskBrush brush(last.x,last.y,x,y,active == Pick ? 0.f : radius);
    last = {x,y};
    const auto& scene = *model.skeletonScene();
    std::vector<MaskBrush::Point> points;
    for (unsigned m = 0; m < scene.mNumMeshes; ++m)
    {
        const auto& mesh = *scene.mMeshes[m];
        const auto& vertices = model.deformedVertices(m);
        points.resize(vertices.size());
        for (unsigned i = 0; i < vertices.size(); ++i)
        {
            const auto& p = vertices[i].Position;
            const auto clip = XMVector4Transform(XMVectorSet(p.x,p.y,p.z,1),transform);
            const float w = XMVectorGetW(clip), z = XMVectorGetZ(clip);
            if (!(w > .0001f && z >= 0 && z <= w)) { points[i] = {0,0,-1}; continue; }
            points[i] = {lo.x+(.5f+.5f*XMVectorGetX(clip)/w)*viewport.z,
                lo.y+(.5f-.5f*XMVectorGetY(clip)/w)*viewport.w,z/w};
        }
        for (unsigned i = 0; i < mesh.mNumFaces; ++i)
        {
            const auto& face = mesh.mFaces[i];
            if (face.mNumIndices == 3) brush.triangle(m,points.data(),face.mIndices);
        }
    }
    for (const auto& hit : brush.hits())
    {
        if (hit.mesh < 0) continue;
        const int id = group(hit.mesh,hit.vertex);
        if (weightMode)
        {
            if (active == Pick || id != region) continue;
            if (data.cloth.enabled && region == Clothes && !skirtVertex[offsets[hit.mesh]+hit.vertex]) continue;
            auto& influence = data.influence[offsets[hit.mesh]+hit.vertex];
            const int next = active == Erase ? 100 : brushWeight;
            if (influence == next) continue;
            if (!strokeRecorded) { history.record(data,false); strokeRecorded = true; message.clear(); }
            influence = static_cast<unsigned char>(next);
            continue;
        }
        if (active == Pick)
        {
            if (id < Count) { region = static_cast<Region>(id); message.clear(); }
            else message = u8"対象外の領域です。部位を選んで塗れます。";
            return;
        }
        if (active == Erase && id != region) continue;
        auto& value = data.paint[offsets[hit.mesh]+hit.vertex];
        const int next = active == Restore ? -1 : active == Erase ? Count : region;
        if (value == next) continue;
        if (!strokeRecorded)
        {
            history.record(data,false);
            strokeRecorded = true;
            message.clear();
        }
        value = static_cast<signed char>(next);
    }
}

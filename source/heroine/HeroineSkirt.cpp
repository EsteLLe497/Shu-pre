#include "framework/main.h"
#include "graphics/renderer.h"
#include "graphics/animation/animationModel.h"
#include "heroine/HeroineSkirt.h"
#include "imgui/imgui.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <locale>

namespace
{
    std::string name(size_t group, bool left, int segment)
    {
        const char* groups[] = { "Front", "Side", "Back" };
        return std::string("J_Sec_") + (left ? "L" : "R") + "_Skirt" + groups[group] + std::to_string(segment) + "_01";
    }
    bool basis(AnimationModel& model, aiVector3D& right)
    {
        aiMatrix4x4 left, r;
        if (!model.boneModelTransform("J_Bip_L_UpperLeg",left) || !model.boneModelTransform("J_Bip_R_UpperLeg",r)) return false;
        right = aiVector3D(r.a4-left.a4,r.b4-left.b4,r.c4-left.c4);
        if (right.SquareLength() < 1e-8f) return false;
        right.Normalize(); return true;
    }
}

bool HeroineSkirt::Settings::valid() const
{
    if (!std::isfinite(strength) || strength < 0 || strength > 1) return false;
    for (const auto& values : {upper,lower}) for (float v : values) if (!std::isfinite(v) || v < -100 || v > 100) return false;
    return true;
}

void HeroineSkirt::bind(AnimationModel& model, const std::string& modelPath)
{
    m_available = 0; settings = {};
    for (size_t group=0;group<3;++group) for (bool left : {true,false}) for (int segment : {1,2})
    { aiMatrix4x4 matrix; if (model.boneModelTransform(name(group,left,segment).c_str(),matrix)) ++m_available; }
    auto path = std::filesystem::u8path(modelPath); path.replace_extension();
    m_path = (path / "skirt-sitting.cfg").u8string();
    std::ifstream morph(path / "skirt-sitting.morph");
    morph.imbue(std::locale::classic());
    m_correctiveMorph = model.loadCorrectiveMorph(morph);
    load(); ++m_revision;
}

void HeroineSkirt::apply(AnimationModel& model, float seatedWeight) const
{
    const float seated = std::isfinite(seatedWeight) ? std::clamp(seatedWeight, 0.0f, 1.0f) : 0.0f;
    if (m_correctiveMorph)
    {
        model.setCorrectiveMorphWeight(settings.enabled ? seated : 0.0f);
        return;
    }
    if (!settings.enabled || !settings.valid() || seated <= 0 || !m_available) return;
    aiVector3D right; if (!basis(model,right)) return;
    const float weight = seated * settings.strength;
    for (size_t group=0;group<3;++group) for (bool left : {true,false}) for (int segment : {1,2})
    {
        const float degrees = (segment == 1 ? settings.upper[group] : settings.lower[group]) * weight;
        aiMatrix4x4 rotation; aiMatrix4x4::Rotation(-degrees * 0.01745329252f,right,rotation);
        model.rotateBoneModelSpace(name(group,left,segment).c_str(),rotation);
    }
}

bool HeroineSkirt::load()
{
    if (m_path.empty()) return false;
    std::ifstream input(std::filesystem::u8path(m_path)); input.imbue(std::locale::classic());
    if (!input)
    { m_status = m_available ? u8"補正設定なし。初期角度を使います（実物を見て調整してください）。" : u8"対応するスカートボーンがありません。"; ++m_revision; return false; }
    Settings candidate; std::string tag, trailing; int version=0, enabled=0;
    if (!(input >> tag >> version >> enabled >> candidate.strength) || tag != "heroineSkirt" || version != 1 || (enabled != 0 && enabled != 1))
    { m_status = u8"読込失敗: 補正設定が不正です。現在値を維持します。"; return false; }
    candidate.enabled = enabled != 0;
    for (auto& v : candidate.upper) input >> v;
    for (auto& v : candidate.lower) input >> v;
    if (!input || (input >> trailing) || !candidate.valid()) { m_status = u8"読込失敗: 角度・強さが範囲外です。現在値を維持します。"; return false; }
    settings = candidate; ++m_revision; m_status = u8"座り用スカート補正を読み込みました。"; return true;
}

bool HeroineSkirt::save()
{
    if (!settings.valid() || m_path.empty()) { m_status = u8"保存失敗: 補正設定が不正です。"; return false; }
    wchar_t temporary[MAX_PATH]{};
    try
    {
        auto target = std::filesystem::u8path(m_path); std::filesystem::create_directories(target.parent_path());
        if (!GetTempFileNameW(target.parent_path().c_str(),L"skt",0,temporary)) throw std::runtime_error("temporary file");
        std::ofstream out(temporary); out.imbue(std::locale::classic());
        out << "heroineSkirt 1\n" << (settings.enabled ? 1 : 0) << ' ' << settings.strength << '\n';
        for (float v : settings.upper) out << v << ' '; out << '\n';
        for (float v : settings.lower) out << v << ' '; out << '\n'; out.close();
        if (!out || !MoveFileExW(temporary,target.c_str(),MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) throw std::runtime_error("write");
        m_status = u8"このモデルの補正設定を保存しました。"; return true;
    }
    catch (...) { if (*temporary) DeleteFileW(temporary); m_status = u8"補正設定を保存できませんでした。"; return false; }
}

void HeroineSkirtPanel::draw(HeroineSkirt& skirt)
{
    if (!ImGui::CollapsingHeader(u8"座り用スカート補正")) return;
    auto& s = skirt.settings;
    if (skirt.hasCorrectiveMorph())
    {
        if (ImGui::Checkbox(u8"着座用の形状補正を使う",&s.enabled)) skirt.changed();
        ImGui::TextWrapped(u8"Sitting中、座面に沿ってスカートの形を補正します。");
    }
    else
    {
        ImGui::Text(u8"対応ボーン: %u / 12",skirt.available());
        bool changed = ImGui::Checkbox(u8"スカート補正を使う",&s.enabled);
        changed |= ImGui::SliderFloat(u8"補正の強さ",&s.strength,0,1,"%.2f");
        const char* labels[] = { u8"前側",u8"横側",u8"後ろ側" };
        for (size_t group=0;group<3;++group)
        {
            ImGui::PushID(static_cast<int>(group)); ImGui::TextUnformatted(labels[group]);
            changed |= ImGui::SliderFloat(u8"根元の角度",&s.upper[group],-100,100,"%.1f deg");
            changed |= ImGui::SliderFloat(u8"裾の折れ角",&s.lower[group],-100,100,"%.1f deg"); ImGui::PopID();
        }
        if (changed) skirt.changed();
        ImGui::TextWrapped(u8"Sittingのときだけ適用します。重力・布物理・身体や椅子との衝突は未実装です。");
    }
    if (ImGui::Button(u8"補正を保存")) skirt.save();
    ImGui::SameLine(); if (ImGui::Button(u8"補正を読込")) skirt.load();
    ImGui::TextWrapped("%s",skirt.status().c_str()); ImGui::TextWrapped("%s",skirt.path().c_str());
}

// =========================================================
// ファイルの情報[TitleUiEditor.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/11
// =========================================================
#include "framework/main.h"
#include "title/TitleUi.h"
#include "title/TitleUiAnimation.h"
#include <cstring>

// =========================================================
// UIの編集と保存は背景の配置設定から分離。1920×1080の基準座標で調整
// =========================================================
void TitleUi::drawEditor()
{
    if (!ImGui::CollapsingHeader(u8"ロゴ・メニューUI",ImGuiTreeNodeFlags_DefaultOpen)) return;
    ImGui::PushID("titleUi");
    ImGui::TextWrapped(u8"1920×1080基準の座標です。ロゴも文字も、1文字ずつ位置・拡大率を変更できます。");
    ImGui::Checkbox(u8"タイトルUIを表示",&settings.enabled);
    ImGui::Checkbox(u8"採用した画像ロゴを使う",&settings.imageLogo);
    ImGui::Checkbox(u8"編集用の範囲枠",&showBounds);
    if (ImGui::Button(u8"登場演出を再生")) { elapsed=0; paused=false; modal=-1; }
    ImGui::SameLine();
    if (ImGui::Button(u8"登場完了の状態")) { elapsed=60; paused=true; modal=-1; }
    ImGui::Checkbox(u8"演出を一時停止",&paused);
    const char* names[]={u8"ロゴ",u8"英語サブタイトル",u8"はじめる",u8"つづきから",u8"おわる"};
    if (ImGui::Combo(u8"編集する項目",&editorItem,names,5)) editorCharacter=0;
    auto& item=settings.items[static_cast<size_t>(editorItem)];
    ImGui::Checkbox(u8"この項目を表示",&item.visible);
    char text[512]{};
    std::memcpy(text,item.text.data(),std::min(item.text.size(),sizeof(text)-1));
    if (ImGui::InputTextMultiline(u8"表示する文字",text,sizeof(text),{0,64}))
    {
        if (TitleUiAnimation::validText(text,titleUiCharacterCount))
        {
            item.text=text; editorCharacter=0;
            status=(editorItem==0 && settings.imageLogo) ? u8"画像ロゴの文字変更は、画像ロゴを外すと反映します。" : "";
        }
    }
    if (editorItem==0 && settings.imageLogo)
    {
        ImGui::Checkbox(u8"画像の縦横比を固定",&lockAspect);
        const float previous=settings.logoWidth;
        if (ImGui::DragFloat(u8"ロゴの幅",&settings.logoWidth,1,100,2400,"%.1f",ImGuiSliderFlags_AlwaysClamp) && lockAspect)
            settings.logoHeight=std::clamp(settings.logoHeight*settings.logoWidth/previous,30.0f,1200.0f);
        ImGui::DragFloat(u8"ロゴの高さ",&settings.logoHeight,1,30,1200,"%.1f",ImGuiSliderFlags_AlwaysClamp);
    }
    const char* fonts[]={u8"しっぽり明朝",u8"Bodoni Moda（英語）",u8"標準フォント"};
    ImGui::Combo(u8"書体",&item.font,fonts,3);
    ImGui::DragFloat(u8"文字サイズ",&item.size,0.25f,8,200,"%.2f",ImGuiSliderFlags_AlwaysClamp);
    ImGui::DragFloat(u8"位置 X",&item.x,0.5f,-2048,4096,"%.1f",ImGuiSliderFlags_AlwaysClamp);
    ImGui::DragFloat(u8"位置 Y",&item.y,0.5f,-1080,2160,"%.1f",ImGuiSliderFlags_AlwaysClamp);
    ImGui::DragFloat(u8"文字の間隔",&item.tracking,0.1f,-30,80,"%.2f",ImGuiSliderFlags_AlwaysClamp);
    ImGui::SliderFloat(u8"行間（文字サイズ比）",&item.lineHeight,0.6f,4,"%.2f");
    ImGui::ColorEdit4(u8"文字・ロゴの色",item.color.data());
    ImGui::DragFloat(u8"登場開始（秒）",&item.start,0.02f,0,15,"%.2f",ImGuiSliderFlags_AlwaysClamp);
    ImGui::DragFloat(u8"登場にかける時間",&item.duration,0.02f,0.1f,8,"%.2f 秒",ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::TreeNode(u8"1文字ごとの微調整"))
    {
        // 改行を除いた文字順。画像ロゴも「サマー」→「リコレクション」の順で対応。
        const std::string_view value=(editorItem==0 && settings.imageLogo) ? std::string_view(u8"サマーリコレクション") : std::string_view(item.text);
        std::array<std::array<char,5>,titleUiCharacterCount> labels{};
        int count=0;
        for (size_t offset=0;offset<value.size() && count<static_cast<int>(labels.size());)
        {
            const auto bytes=TitleUiAnimation::characterBytes(value,offset);
            if (!bytes) break;
            if (value[offset]!='\n') std::memcpy(labels[static_cast<size_t>(count++)].data(),value.data()+offset,bytes);
            offset+=bytes;
        }
        editorCharacter=std::clamp(editorCharacter,0,std::max(0,count-1));
        if (count>0 && ImGui::BeginCombo(u8"文字を選択",labels[static_cast<size_t>(editorCharacter)].data()))
        {
            for (int i=0;i<count;++i)
            {
                ImGui::PushID(i);
                if (ImGui::Selectable(labels[static_cast<size_t>(i)].data(),editorCharacter==i)) editorCharacter=i;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        auto& character=item.characters[static_cast<size_t>(editorCharacter)];
        ImGui::DragFloat(u8"文字の移動 X",&character.x,0.2f,-1000,1000,"%.2f",ImGuiSliderFlags_AlwaysClamp);
        ImGui::DragFloat(u8"文字の移動 Y",&character.y,0.2f,-1000,1000,"%.2f",ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderFloat(u8"文字の拡大率",&character.scale,0.25f,3,"%.2f");
        ImGui::DragFloat(u8"後ろの文字を送る量",&character.advance,0.2f,-100,100,"%.2f",ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderFloat(u8"文字の不透明度",&character.opacity,0,1,"%.2f");
        if (ImGui::Button(u8"この文字を戻す")) character={};
        ImGui::SameLine();
        if (ImGui::Button(u8"全ての文字を戻す")) item.characters={};
        ImGui::TreePop();
    }
    if (ImGui::TreeNode(u8"登場時の粒子・背景"))
    {
        ImGui::SliderInt(u8"粒子の上限",&settings.particleCount,0,128);
        ImGui::SliderFloat(u8"粒子の大きさ",&settings.particleSize,0.3f,5,"%.2f");
        ImGui::SliderFloat(u8"粒子の光のにじみ",&settings.particleGlow,0,1,"%.2f");
        ImGui::SliderFloat(u8"文字の後ろの暗さ",&settings.shade,0,0.7f,"%.2f");
        ImGui::TreePop();
    }
    if (ImGui::Button(u8"UI設定を保存")) status=settings.save() ? u8"UI設定を保存しました。" : u8"UI設定を保存できませんでした。";
    ImGui::SameLine();
    if (ImGui::Button(u8"UI設定を読込")) status=settings.load() ? u8"UI設定を読み込みました。" : u8"有効なUI設定がありません。";
    if (ImGui::Button(u8"UIだけ初期配置へ")) { settings={}; elapsed=0; paused=false; }
    ImGui::TextWrapped("%s",status.c_str());
    ImGui::TextDisabled(u8"つづきから：本編のセーブ・再開機能の接続待ち");
    ImGui::PopID();
}

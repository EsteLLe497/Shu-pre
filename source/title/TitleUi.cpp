// =========================================================
// ファイルの情報[TitleUi.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/11
// =========================================================
#include "framework/main.h"
#include "title/TitleUi.h"
#include "title/TitleUiAnimation.h"
#include <cmath>
#include <cfloat>

void TitleUi::init()
{
    settings.load();
    if (!loadLogo()) status=u8"ロゴ画像を読み込めません。文字モードで表示します。";
    elapsed=0; selected=0; modal=-1;
    selectionTime=0;
    selectionAmounts={};
}

void TitleUi::shutdown() { logo.Reset(); }
void TitleUi::update(float seconds)
{
    if (!std::isfinite(seconds) || seconds<=0) return;
    const float delta=std::min(seconds,0.1f);
    if (!paused) elapsed=std::min(elapsed+static_cast<double>(delta),60.0);
    // 登場演出を止めても、メニュー操作への反応は継続する。
    selectionTime=std::fmod(selectionTime+delta,6.283185307179586);
    const float blend=1-std::exp(-12.0f*delta);
    for (size_t i=0;i<selectionAmounts.size();++i)
    {
        const float target=static_cast<int>(i)==selected ? 1.0f : 0.0f;
        selectionAmounts[i]+=(target-selectionAmounts[i])*blend;
    }
}

// =========================================================
// 共通ImGuiへ描画を積む。背景リストなので設定ウィンドウを遮らない
// =========================================================
TitleUi::Action TitleUi::draw(bool editorOpen,bool interactive)
{
    voiceSelection=-1;
    if (!settings.enabled || !settings.valid()) return Action::none;
    auto& io=ImGui::GetIO();
    scale=std::max(0.1f,std::min(io.DisplaySize.x/1920.0f,io.DisplaySize.y/1080.0f));
    origin={(io.DisplaySize.x-1920*scale)*0.5f,(io.DisplaySize.y-1080*scale)*0.5f};
    auto& list=*ImGui::GetBackgroundDrawList();
    const auto shade=static_cast<unsigned int>(settings.shade*255);
    // 左側だけを静かに落とし、車窓の夕日とヒロインの明るさは維持する。
    list.AddRectFilledMultiColor({0,0},{io.DisplaySize.x*0.67f,io.DisplaySize.y},
        IM_COL32(12,14,16,shade),IM_COL32(12,14,16,0),IM_COL32(12,14,16,0),IM_COL32(12,14,16,shade));
    const bool mouse=interactive && GetFocus()==GetWindow() && !io.WantCaptureMouse;
    const bool keyboard=interactive && GetFocus()==GetWindow() && !editorOpen && !io.WantTextInput && !io.WantCaptureKeyboard;
    // 編集で非表示にした項目へキーボード選択を残さない。
    if (!settings.items[static_cast<size_t>(selected)+2].visible)
        selected=settings.items[2].visible ? 0 : 2;
    const bool click=mouse && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool pointerMoved=mouse && (io.MouseDelta.x!=0 || io.MouseDelta.y!=0);
    int activate=-1;
    for (size_t i=0;i<settings.items.size();++i)
    {
        const auto& item=settings.items[i];
        if (!item.visible) continue;
        const float phase=TitleUiAnimation::progress(elapsed,item.start,item.duration);
        if (i==0 && settings.imageLogo && logo) drawLogo(list,phase);
        else
        {
            const auto layout=layoutText(item);
            bounds[i]=layout.bounds;
            float alpha=1;
            if (i>=2)
            {
                const float amount=selectionAmounts[i-2];
                const float breath=0.5f+0.5f*std::sin(static_cast<float>(selectionTime));
                alpha=i==3 ? 0.28f+amount*(0.30f+0.05f*breath)
                    : 0.68f+amount*(0.26f+0.06f*breath);
                // 文字の配置は保ち、左のひし形と下線で選択状態を伝える。
                bounds[i].low.x-=item.size*scale*0.85f;
                bounds[i].high.y+=item.size*scale*0.12f;
            }
            drawText(list,item,layout,phase,alpha);
            if (i>=2) drawMenuSelection(list,item,layout,phase,selectionAmounts[i-2]);
        }
        drawParticles(list,bounds[i],item,31u+static_cast<unsigned int>(i)*139u);
        if (showBounds && editorOpen)
            list.AddRect(bounds[i].low,bounds[i].high,IM_COL32(155,204,225,160));
        if (i>=2 && modal<0 && (pointerMoved || click) && phase>=1 && bounds[i].contains(io.MousePos))
        {
            selected=static_cast<int>(i)-2;
            if (click) voiceSelection=activate=selected;
        }
    }
    if (modal>=0) return drawConfirmation(list,keyboard);
    if (keyboard)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow,false) || ImGui::IsKeyPressed(ImGuiKey_DownArrow,false))
        {
            const int direction=ImGui::IsKeyPressed(ImGuiKey_UpArrow,false) ? -1 : 1;
            for (int step=1;step<=3;++step)
            {
                const int next=(selected+direction*step+3)%3;
                const auto& candidate=settings.items[static_cast<size_t>(next)+2];
                if (candidate.visible && elapsed>=candidate.start+candidate.duration) { selected=next; break; }
            }
        }
        const auto& item=settings.items[static_cast<size_t>(selected)+2];
        if (item.visible && elapsed>=item.start+item.duration && ImGui::IsKeyPressed(ImGuiKey_Enter,false))
            activate=selected;
    }
    if (activate==0 || activate==2) { modal=activate; confirmChoice=1; }
    return Action::none;
}

TitleUi::Action TitleUi::drawConfirmation(ImDrawList& list,bool keyboard)
{
    const auto size=ImGui::GetIO().DisplaySize;
    list.AddRectFilled({0,0},size,IM_COL32(10,12,14,140));
    const auto low=screen(610,390), high=screen(1310,650);
    list.AddRectFilled(low,high,IM_COL32(31,31,32,247),4*scale);
    list.AddRect({low.x,low.y},{high.x,high.y},IM_COL32(225,221,211,50),4*scale);
    auto* font=fontFor(0);
    const char* message=modal==0 ? u8"はじめから始めますか？" : u8"ゲームを終了しますか？";
    const float fontSize=31*scale;
    const auto textSize=font->CalcTextSizeA(fontSize,FLT_MAX,0,message);
    list.AddText(font,fontSize,{(size.x-textSize.x)*0.5f,low.y+54*scale},IM_COL32(243,241,235,255),message);
    if (keyboard && (ImGui::IsKeyPressed(ImGuiKey_LeftArrow,false)
        || ImGui::IsKeyPressed(ImGuiKey_RightArrow,false))) confirmChoice=1-confirmChoice;
    int activate=-1;
    for (int i=0;i<2;++i)
    {
        const Bounds area{screen(735+i*260.0f,544),screen(925+i*260.0f,608)};
        const bool hover=GetFocus()==GetWindow() && !ImGui::GetIO().WantCaptureMouse && area.contains(ImGui::GetIO().MousePos);
        if (hover) { confirmChoice=i; if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) activate=i; }
        const bool chosen=confirmChoice==i;
        list.AddRectFilled(area.low,area.high,chosen ? IM_COL32(230,226,216,24) : IM_COL32(230,226,216,0),2*scale);
        const char* label=i==0 ? u8"はい" : u8"いいえ";
        const auto labelSize=font->CalcTextSizeA(28*scale,FLT_MAX,0,label);
        list.AddText(font,28*scale,{(area.low.x+area.high.x-labelSize.x)*0.5f,area.low.y+12*scale},
            chosen ? IM_COL32(249,247,239,255) : IM_COL32(180,182,184,255),label);
    }
    if (keyboard && ImGui::IsKeyPressed(ImGuiKey_Enter,false)) activate=confirmChoice;
    if (activate==0) { const auto action=modal==0 ? Action::start : Action::quit; modal=-1; return action; }
    if (activate==1) modal=-1;
    return Action::none;
}

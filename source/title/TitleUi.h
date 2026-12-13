// =========================================================
// ファイルの情報[TitleUi.h]
// 制作者:Masatora Tanaka        日付：2026/12/11
// =========================================================
#pragma once
#include "title/TitleUiSettings.h"
#include "imgui/imgui.h"
#include <d3d11.h>
#include <wrl/client.h>

// 背景・人物の描画から独立したタイトルUI。素材は初回だけ読み込む。
class TitleUi
{
public:
    enum class Action { none, start, quit };
    static void initFonts();
    static void resetFonts();
    void init();
    void restart();
    void shutdown();
    void update(float seconds);
    Action draw(bool editorOpen,bool interactive,int voiceItem);
    int spokenItem() const { return voiceSelection; }
    int chosenItem() const { return chosen ? selected : -1; }
    bool hasMenuSelection() const;
    void drawEditor();
    void escape() { chosen=false; }

private:
    struct Bounds
    {
        ImVec2 low{}, high{};
        bool contains(ImVec2 point) const
        { return point.x>=low.x && point.y>=low.y && point.x<=high.x && point.y<=high.y; }
    };
    struct Glyph
    {
        ImVec2 position{};
        float size=0, alpha=1;
        size_t offset=0, bytes=0;
    };
    struct TextLayout
    {
        Bounds bounds;
        std::array<Glyph,titleUiCharacterCount> glyphs{};
        size_t count=0;
    };

    ImFont* fontFor(int index) const;
    bool loadLogo();
    TextLayout layoutText(const TitleUiItem& item) const;
    void drawText(ImDrawList& list,const TitleUiItem& item,const TextLayout& layout,float progress,float alpha) const;
    void drawMenuSelection(ImDrawList& list,const TitleUiItem& item,const TextLayout& layout,float progress,
        float amount,bool armed,bool playing) const;
    void drawLogo(ImDrawList& list,float progress);
    void drawLogoRegion(ImDrawList& list,Bounds target,ImVec2 uvLow,ImVec2 uvHigh,float progress,float alpha) const;
    void drawParticles(ImDrawList& list,const Bounds& bounds,const TitleUiItem& item,unsigned int seed) const;
    ImVec2 screen(float x,float y) const { return { origin.x+x*scale,origin.y+y*scale }; }

    TitleUiSettings settings;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> logo;
    std::array<Bounds,titleUiItemCount> bounds{};
    ImVec2 origin{};
    double elapsed=0;
    double selectionTime=0;
    std::array<float,3> selectionAmounts{}; // 選択の切替を滑らかに補間する。
    float scale=1;
    int selected=0, editorItem=0, editorCharacter=0;
    int voiceSelection=-1;
    bool chosen=false, paused=false, showBounds=false, lockAspect=true;
    std::string status;
};

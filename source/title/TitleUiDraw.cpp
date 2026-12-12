// =========================================================
// ファイルの情報[TitleUiDraw.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/11
// =========================================================
#include "framework/main.h"
#include "title/TitleUi.h"
#include "title/TitleUiAnimation.h"
#include <cfloat>

namespace
{
    ImU32 color(const std::array<float,4>& value,float alpha)
    {
        return ImGui::ColorConvertFloat4ToU32({value[0],value[1],value[2],value[3]*alpha});
    }
    void feather(ImDrawList& list,int first,float left,float width,float phase)
    {
        for (int i=first;i<list.VtxBuffer.Size;++i)
        {
            auto& vertex=list.VtxBuffer[i];
            const float fade=TitleUiAnimation::visibility((vertex.pos.x-left)/std::max(width,1.0f),phase);
            const auto alpha=static_cast<ImU32>((vertex.col>>IM_COL32_A_SHIFT)*fade);
            vertex.col=(vertex.col&~IM_COL32_A_MASK)|(alpha<<IM_COL32_A_SHIFT);
        }
    }
}

TitleUi::TextLayout TitleUi::layoutText(const TitleUiItem& item) const
{
    TextLayout result;
    const auto base=screen(item.x,item.y);
    result.bounds={base,base};
    auto* font=fontFor(item.font);
    float x=0,y=0;
    for (size_t offset=0;offset<item.text.size() && result.count<titleUiCharacterCount;)
    {
        const auto bytes=TitleUiAnimation::characterBytes(item.text,offset);
        if (!bytes) break;
        if (item.text[offset]=='\n') { x=0; y+=item.size*item.lineHeight; offset+=bytes; continue; }
        const auto& edit=item.characters[result.count];
        auto& glyph=result.glyphs[result.count++];
        glyph.position=screen(item.x+x+edit.x,item.y+y+edit.y);
        glyph.size=item.size*edit.scale*scale;
        glyph.alpha=edit.opacity;
        glyph.offset=offset; glyph.bytes=bytes;
        const auto measured=font->CalcTextSizeA(glyph.size,FLT_MAX,0,item.text.data()+offset,item.text.data()+offset+bytes);
        result.bounds.low.x=std::min(result.bounds.low.x,glyph.position.x);
        result.bounds.low.y=std::min(result.bounds.low.y,glyph.position.y);
        result.bounds.high.x=std::max(result.bounds.high.x,glyph.position.x+measured.x);
        result.bounds.high.y=std::max(result.bounds.high.y,glyph.position.y+glyph.size);
        x+=measured.x/scale+item.tracking+edit.advance;
        offset+=bytes;
    }
    return result;
}

// 字形を1文字ずつ積み、表示境界の頂点αだけを変える。追加の描画パスは不要。
void TitleUi::drawText(ImDrawList& list,const TitleUiItem& item,const TextLayout& layout,float phase,float alpha) const
{
    const float appear=TitleUiAnimation::opacity(phase);
    if (appear<=0) return;
    auto* font=fontFor(item.font);
    for (size_t i=0;i<layout.count;++i)
    {
        const auto& glyph=layout.glyphs[i];
        const int first=list.VtxBuffer.Size;
        list.AddText(font,glyph.size,glyph.position,color(item.color,alpha*appear*glyph.alpha),
            item.text.data()+glyph.offset,item.text.data()+glyph.offset+glyph.bytes);
        if (phase<1) feather(list,first,layout.bounds.low.x,layout.bounds.high.x-layout.bounds.low.x,phase);
    }
}

// 選択を確定待ちにするとひし形を塗り、台詞の再生中は暖色で表示する。
// 文字サイズ・個別配置の編集に追従し、選択が外れると滑らかに消える。
void TitleUi::drawMenuSelection(ImDrawList& list,const TitleUiItem& item,
    const TextLayout& layout,float phase,float amount,bool armed,bool playing) const
{
    const float appear=TitleUiAnimation::smooth((phase-0.75f)/0.25f);
    const float opacity=amount*appear*item.color[3];
    if (opacity<0.005f || layout.count==0) return;
    const float textSize=item.size*scale;
    const float radius=textSize*0.18f;
    const ImVec2 center{layout.bounds.low.x-textSize*0.6f,layout.bounds.low.y+textSize*0.54f};
    const int alpha=static_cast<int>(opacity*255);
    const auto tint=playing ? IM_COL32(255,221,157,alpha) : IM_COL32(255,255,255,alpha);
    const float thickness=std::max(1.0f,scale);
    const ImVec2 top{center.x,center.y-radius}, right{center.x+radius,center.y};
    const ImVec2 bottom{center.x,center.y+radius}, left{center.x-radius,center.y};
    if (armed) list.AddQuadFilled(top,right,bottom,left,tint);
    else list.AddQuad(top,right,bottom,left,tint,thickness);
    const float y=layout.bounds.high.y+textSize*0.08f;
    const float width=(layout.bounds.high.x-layout.bounds.low.x)*TitleUiAnimation::smooth(amount);
    list.AddLine({layout.bounds.low.x,y},{layout.bounds.low.x+width,y},tint,thickness);
}

void TitleUi::drawLogoRegion(ImDrawList& list,Bounds target,ImVec2 uvLow,ImVec2 uvHigh,float phase,float alpha) const
{
    const auto tint=color(settings.items[0].color,alpha*TitleUiAnimation::opacity(phase));
    const ImTextureRef texture(static_cast<void*>(logo.Get()));
    if (phase>=1) { list.AddImage(texture,target.low,target.high,uvLow,uvHigh,tint); return; }
    const float width=bounds[0].high.x-bounds[0].low.x;
    const float front=bounds[0].low.x+TitleUiAnimation::edge(phase)*width;
    const float fadeStart=front-width*0.14f;
    const float targetWidth=target.high.x-target.low.x;
    const auto segment=[&](float left,float right,bool faded)
    {
        if (right<=left) return;
        const float lowU=uvLow.x+(uvHigh.x-uvLow.x)*(left-target.low.x)/targetWidth;
        const float highU=uvLow.x+(uvHigh.x-uvLow.x)*(right-target.low.x)/targetWidth;
        const int first=list.VtxBuffer.Size;
        list.AddImage(texture,{left,target.low.y},{right,target.high.y},{lowU,uvLow.y},{highU,uvHigh.y},tint);
        if (faded) feather(list,first,bounds[0].low.x,width,phase);
    };
    segment(target.low.x,std::min(target.high.x,fadeStart),false);
    segment(std::max(target.low.x,fadeStart),std::min(target.high.x,front),true);
}

// 採用ロゴを通常は1枚で描き、個別調整がある時だけ文字単位に分ける。
void TitleUi::drawLogo(ImDrawList& list,float phase)
{
    const auto& item=settings.items[0];
    const auto low=screen(item.x,item.y);
    bounds[0]={low,{low.x+settings.logoWidth*scale,low.y+settings.logoHeight*scale}};
    if (phase<=0) return;
    bool separate=item.tracking!=0;
    for (size_t i=0;i<10;++i) separate|=item.characters[i].adjusted();
    if (!separate) { drawLogoRegion(list,bounds[0],{0,0},{1,1},phase,1); return; }
    struct Region { float left,top,right,bottom; };
    // 元の字形を分割するだけなので、全て初期値なら元画像と同じ構図になる。
    constexpr Region regions[]={
        {0,0,237,190},{237,0,350,190},{350,0,480,190},
        {0,190,220,400},{220,190,365,400},{365,190,540,400},{540,190,680,400},
        {680,190,816,400},{816,190,935,400},{935,190,1280,400}
    };
    float advance=0;
    for (size_t i=0;i<10;++i)
    {
        if (i==3) advance=0;
        const auto& region=regions[i];
        const auto& edit=item.characters[i];
        const float x=item.x+region.left/1280*settings.logoWidth+edit.x+advance;
        const float y=item.y+region.top/400*settings.logoHeight+edit.y;
        const auto start=screen(x,y);
        const Bounds target{start,{start.x+(region.right-region.left)/1280*settings.logoWidth*scale*edit.scale,
            start.y+(region.bottom-region.top)/400*settings.logoHeight*scale*edit.scale}};
        drawLogoRegion(list,target,{region.left/1280,region.top/400},{region.right/1280,region.bottom/400},phase,edit.opacity);
        advance+=item.tracking+edit.advance;
    }
    // 夕日と水平線は独立した飾りとして残し、文字の移動で消さない。
    const Bounds ornament{screen(item.x+480.0f/1280*settings.logoWidth,item.y),
        screen(item.x+settings.logoWidth,item.y+190.0f/400*settings.logoHeight)};
    drawLogoRegion(list,ornament,{480.0f/1280,0},{1,190.0f/400},phase,1);
}

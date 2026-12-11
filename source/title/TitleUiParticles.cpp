// =========================================================
// ファイルの情報[TitleUiParticles.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/11
// =========================================================
#include "framework/main.h"
#include "title/TitleUi.h"
#include "title/TitleUiAnimation.h"
#include <cmath>

// 生成時刻から位置を求める固定上限の粒子。配列確保や寿命管理・ソートは不要。
void TitleUi::drawParticles(ImDrawList& list,const Bounds& area,const TitleUiItem& item,unsigned int seed) const
{
    using namespace TitleUiAnimation;
    if (settings.particleCount<1 || elapsed<item.start-0.1f || elapsed>item.start+item.duration+0.85f) return;
    const float width=area.high.x-area.low.x, height=area.high.y-area.low.y;
    for (int i=0;i<settings.particleCount;++i)
    {
        const float fraction=i/static_cast<float>(std::max(1,settings.particleCount-1));
        const float born=item.start+fraction*item.duration;
        const float age=static_cast<float>(elapsed)-born;
        if (age < -0.1f || age > 0.85f) continue;
        const float a=random(seed+i), b=random(seed+i+701), c=random(seed+i+1421);
        const float front=edge(fraction);
        const ImVec2 point{
            area.low.x+front*width+age*(72+a*60)*scale,
            area.low.y+height*(0.12f+b*0.76f)+(std::sin(age*4+a*6.283f)*5.6f-age*(15+c*28))*scale
        };
        const float life=smooth((age+0.1f)/0.2f)*(1-smooth((age-0.12f)/0.73f));
        const float alpha=life*(0.4f+a*0.45f)*item.color[3];
        const float radius=settings.particleSize*(0.35f+c*0.65f)*scale;
        const auto glow=static_cast<unsigned int>(alpha*settings.particleGlow*48);
        list.AddCircleFilled(point,radius*5,IM_COL32(255,221,163,glow),8);
        list.AddCircleFilled(point,radius*2.2f,IM_COL32(255,227,176,static_cast<int>(glow*1.6f)),8);
        list.AddCircleFilled(point,radius,IM_COL32(255,241,208,static_cast<int>(alpha*220)),6);
        list.AddLine({point.x-5*scale,point.y+scale},point,IM_COL32(255,223,163,static_cast<int>(alpha*65)),0.7f*scale);
    }
}

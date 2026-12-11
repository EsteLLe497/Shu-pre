// =========================================================
// ファイルの情報[TitleUiTests.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/11
// =========================================================
#include "title/TitleUiSettings.h"
#include "title/TitleUiAnimation.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>

int main()
{
    namespace animation = TitleUiAnimation;
    assert(animation::validText(u8"夏\nrecollection",96));
    assert(!animation::validText("\xc0\xaf",96));
    assert(!animation::validText("\xed\xa0\x80",96));
    assert(!animation::validText(std::string(97,'a'),96));
    assert(animation::progress(0,0.35f,1.8f)==0);
    assert(animation::progress(4,0.35f,1.8f)==1);
    assert(animation::visibility(0,0)==0);
    assert(animation::visibility(1,1)==1);
    assert(animation::visibility(0.1f,0.5f)>animation::visibility(0.9f,0.5f));
    float previous=0;
    for (int i=0;i<=100;++i)
    {
        const auto value=animation::visibility(0.5f,i/100.0f);
        assert(value>=previous); previous=value;
    }

    // 隔離した作業フォルダだけを使い、ゲームの保存済み配置を変更しない。
    std::filesystem::create_directories("asset/ui/title");
    TitleUiSettings original;
    assert(original.valid());
    original.items[1].text=u8"夏の記憶 \"summer\"\nsecond line";
    original.items[1].characters[3]={12,-4,1.2f,7,0.4f};
    original.items[1].font=0;
    original.items[2].visible=false;
    original.particleCount=0;
    assert(original.save());
    TitleUiSettings loaded;
    assert(loaded.load());
    assert(loaded.items[1].text==original.items[1].text);
    assert(loaded.items[1].characters[3].x==12);
    assert(loaded.items[1].characters[3].opacity==0.4f);
    assert(!loaded.items[2].visible && loaded.particleCount==0);
    std::ifstream saved("asset/ui/title/layout.cfg");
    std::ostringstream contents; contents<<saved.rdbuf(); saved.close();
    const auto good=contents.str();
    const auto reject=[&](const std::string& bad)
    {
        {std::ofstream file("asset/ui/title/layout.cfg");file<<bad;}
        assert(!loaded.load());
        assert(loaded.items[1].text==original.items[1].text);
    };
    reject(good.substr(0,good.size()/2));
    reject(good+" unexpected");
    auto duplicate=good;
    const auto row=duplicate.find("3 12 -4");
    assert(row!=std::string::npos);
    const auto count=duplicate.rfind(" 1\n",row);
    assert(count!=std::string::npos);
    duplicate.replace(count,3," 2\n");
    const auto end=duplicate.find('\n',row)+1;
    duplicate.insert(end,duplicate.substr(row,end-row));
    reject(duplicate);
    loaded.items[0].x=std::numeric_limits<float>::quiet_NaN();
    assert(!loaded.valid() && !loaded.save());
    std::cout<<"Title UI: reveal, UTF-8, persistence and corrupt input checks passed.\n";
}

#include "../Speech/SpeechSession.h"
#include <winrt/base.h>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace
{
    int checks = 0;
    void check(bool value,const char* name) { ++checks; if (!value) { std::cerr << name << '\n'; std::exit(1); } }
    void append(std::vector<unsigned char>& b,unsigned int value,int size) { for(int i=0;i<size;++i)b.push_back(static_cast<unsigned char>(value>>(i*8))); }
    std::vector<unsigned char> pcm()
    {
        std::vector<unsigned char> b; auto tag=[&](const char* s){b.insert(b.end(),s,s+4);};
        tag("RIFF");append(b,36+48000,4);tag("WAVE");tag("fmt ");append(b,16,4);append(b,1,2);append(b,1,2);
        append(b,24000,4);append(b,48000,4);append(b,2,2);append(b,16,2);tag("data");append(b,48000,4);b.resize(48044);return b;
    }
    bool wait(Speech::Session& session, Speech::Result& result)
    {
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(3);
        while(std::chrono::steady_clock::now()<end) { if(session.poll(result))return true;std::this_thread::sleep_for(std::chrono::milliseconds(5)); } return false;
    }
}
int main(int argc,char** argv)
{
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    using namespace Speech;
    Wave wave; auto bytes=pcm();
    check(parseWave(bytes,wave) && wave.duration()==1 && wave.rate==24000,"PCM WAV and sample-derived duration");
    auto bad=bytes;bad.pop_back();check(!parseWave(bad,wave),"truncated RIFF rejected");
    bad=bytes;bad[0]='x';check(!parseWave(bad,wave),"invalid container rejected");
    bad=bytes;bad[34]=8;check(!parseWave(bad,wave),"unsupported bit depth rejected");
    bad=bytes;bad[32]=4;check(!parseWave(bad,wave),"inconsistent block alignment rejected");
    bad=bytes;bad[22]=0;check(!parseWave(bad,wave),"zero channels rejected");
    bad=bytes;bad[40]=255;check(!parseWave(bad,wave),"oversized data chunk rejected");
    bad=bytes;bad.resize(32*1024*1024+1);check(!parseWave(bad,wave),"response size limit");
    Config c;check(c.valid(),"default config valid");c.port=0;check(!c.valid(),"zero port invalid");c.port=65536;check(!c.valid(),"port overflow invalid");
    c={};c.speed=0;check(!c.valid(),"invalid speed rejected");c={};c.volume=2;check(!c.valid(),"invalid volume rejected");
    c={};c.timeoutSeconds=121;check(!c.valid(),"timeout bounded");
    const auto root=std::filesystem::path(".codex-build")/("speech-tests-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);const auto path=(root/"voice.json").string();std::string error;
    c={};c.enabled=true;c.style=4000000000u;
    check(saveConfig(path,c,error),"voice config saved atomically");Config loaded;
    check(loadConfig(path,loaded,error) && loaded.style==c.style && loaded.enabled,"unsigned style ID preserved");
    {std::ofstream f(path);f<<"{}";}
    check(!loadConfig(path,loaded,error) && loaded.style==c.style,"invalid config preserves previous value");
    std::filesystem::remove(path);
    check(loadConfig(path,loaded,error) && !loaded.enabled,"missing voice config defaults to subtitles only");
    std::atomic_bool entered=false;
    Session session([&](const Request& request,const std::atomic_bool& cancel){
        Result r;r.success=true;r.status=request.text;
        if(request.text=="old") {entered=true;while(!cancel)std::this_thread::sleep_for(std::chrono::milliseconds(1));}
        return r;
    });
    session.submit({{},"old",false});
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
    while(!entered && std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(1));
    check(entered,"worker started old utterance");session.submit({{},"new",false});Result r;
    check(wait(session,r) && r.status=="new","new utterance rejects old cancelled audio");
    session.submit({{},"cancelled",false});session.cancel();std::this_thread::sleep_for(std::chrono::milliseconds(30));
    check(!session.poll(r),"cancel invalidates queued and ready result");
    session.submit({{},"next",false});check(wait(session,r) && r.status=="next","worker reusable after cancellation");
    Config real;
    check(loadConfig("asset/ai/heroines/norika/voice.json",real,error) && real.valid(),"Norika voice config valid");
    if(argc>1 && std::string(argv[1])=="--live")
    {
        std::atomic_bool cancelled=false;auto voices=generate({real,"",true},cancelled);
        check(voices.success && !voices.voices.empty(),"live speaker list");
        auto voice=generate({real,u8"うん。さっき声をかけてくれたよね。どうしたの？",false},cancelled);
        if(!voice.success)std::cerr<<voice.status<<'\n';
        check(voice.success && voice.wave.duration()>0,"live Mai synthesis and WAV validation");
        std::cout<<"Live WAV duration: "<<voice.wave.duration()<<" seconds\n";
    }
    std::filesystem::remove(root);
    std::cout<<checks<<" speech checks passed\n";
}

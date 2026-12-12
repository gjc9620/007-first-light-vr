// SPDX-License-Identifier: GPL-3.0-or-later
#include "frame_trace.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace fs=std::filesystem;
using namespace flvr::timing;
using namespace std::chrono_literals;
namespace {
void expect(bool value,const char* reason){if(!value)throw std::runtime_error(reason);}
void wait_ready(Recorder& recorder){
    const auto limit=std::chrono::steady_clock::now()+35s;
    while(std::string_view(recorder.status())!="saved"){
        expect(std::string_view(recorder.status())!="failed","recording failed");
        expect(std::chrono::steady_clock::now()<limit,"recording timed out");
        std::this_thread::sleep_for(5ms);
    }
}
void verify(const fs::path& folder,Ns rows,Ns lost,bool complete){
    unsigned files=0;
    for(const auto& file:fs::directory_iterator(folder)){
        expect(file.path().extension()==".tsv","partial file left behind");
        ++files;
        std::ifstream input(file.path());
        std::string header,columns,line;
        std::getline(input,header);std::getline(input,columns);
        std::istringstream info(header);
        std::string magic;Ns begin=0,end=0,dropped=0,done=0;
        info>>magic>>begin>>end>>dropped>>done;
        expect(magic=="FLVR_PACING_V1"&&end>begin&&lost==dropped&&done==unsigned(complete),"bad header");
        expect(columns=="kind\tns\trig\tprofile\tpresent\tupdate\teye\trenderer\twidth\theight\ta\tb\tc\td\te","bad columns");
        Ns count=0;
        while(std::getline(input,line)){
            expect(std::count(line.begin(),line.end(),'\t')==14,"incomplete row");
            std::istringstream fields(line);
            std::string kind;Ns ns=0;
            fields>>kind>>ns;
            expect(ns>=begin&&ns<end,"timestamp outside window");
            ++count;
        }
        expect(count==rows,"incorrect row count");
    }
    expect(files==1,"unexpected file count");
}
// Optional end-to-end producer fixture. Its timestamps are synthetic. The
// fixed window is real so the writer also exercises normal deadline expiry.
void synthetic(const fs::path& root){
    expect(!fs::exists(root),"fixture output directory must be new");
    Recorder recorder(root);
    expect(recorder.request(),"start fixture");
    const auto start=now_ns();
    for(unsigned i=0;i<3600;++i){
        const auto time=start+3'000'000+(i/2)*1'000'000'000ull/60+(i%2)*5'000'000;
        FrameId key{7,9,300+i,45+i,i+1,i+1,1500,1100};
        const auto queue=time-1'500'000;
        const auto draw=queue-300'000;
        const auto stamp=900'000'000'000ull+i*8'000'000ull;
        recorder.push({Kind::offered,queue,key,{draw,draw+100'000,draw+101'000,draw+155'000,0}});
        recorder.push({Kind::accepted,time,key,{draw,queue,time-1'400'000,time-400'000,time-180'000}});
        recorder.push({Kind::gpu,time+50'000,key,{stamp,stamp+4000,stamp+16000,stamp+16000,stamp+32000}});
    }
    wait_ready(recorder);
    verify(root,10800,0,true);
    std::cout<<"Synthetic data only: 3600 accepted pairs in 30 seconds with alternating late intervals.\n";
}
struct Workspace {
    fs::path path=fs::temp_directory_path()/("FirstLightVR-trace-test-"+std::to_string(now_ns()));
    Workspace(){expect(fs::create_directory(path),"temporary workspace unavailable");}
    ~Workspace(){std::error_code ec;fs::remove_all(path,ec);}
};
}
int main(int argc,char** argv)try{
    if(argc==3&&std::string_view(argv[1])=="--synthetic"){synthetic(argv[2]);return 0;}
    expect(argc==1,"unexpected arguments");
    Workspace work;
    {
        Recorder rec(work.path/"multi",500'000'000,4096);
        rec.push({Kind::error,now_ns()});
        expect(rec.request()&&!rec.request(),"reentrant request");
        rec.push({Kind::error,1});
        rec.push({Kind::error,now_ns()+1'000'000'000ull});
        std::array<std::thread,4> threads;
        for(auto& t:threads)t=std::thread([&rec]{
            for(int i=0;i<1000;++i)rec.push({Kind::skipped,now_ns()});
        });
        for(auto& t:threads)t.join();
        wait_ready(rec);
        verify(work.path/"multi",4000,0,true);
        expect(!rec.active()&&rec.request(),"cannot rearm");
        rec.push({Kind::theatre,now_ns()});
    }
    unsigned files=0;
    for(const auto& file:fs::directory_iterator(work.path/"multi")){(void)file;++files;}
    expect(files==2,"second trace missing");
    {
        Recorder rec(work.path/"overflow",100'000'000,8);
        expect(rec.request(),"start overflow");
        for(int i=0;i<11;++i)rec.push({Kind::error,now_ns()});
        wait_ready(rec);
    }
    verify(work.path/"overflow",8,3,true);
    {
        Recorder rec(work.path/"interrupt");
        expect(rec.request(),"start interruption");
        rec.push({Kind::theatre,now_ns()});
    }
    verify(work.path/"interrupt",1,0,false);
    std::cout<<"Recorder passed concurrency, rearm, late rows, capacity, timeout and interruption.\n";
    return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "frame_trace.hpp"
#include <algorithm>
#include <fstream>
#include <locale>
#include <stdexcept>
#include <string>
#include <utility>

namespace flvr::timing {
namespace {
constexpr const char* names[]={"offered","accepted","gpu","skipped","theatre","error","present"};
}
Recorder::Recorder(std::filesystem::path folder,Ns durationNs,size_t capacity)
    :directory(std::move(folder)),length(durationNs),buffer(capacity){
    if(directory.empty()||!length||!capacity||length>60'000'000'000ull)
        throw std::invalid_argument("Invalid paired frame trace parameters");
    writer=std::thread([this]{run();});
}
Recorder::~Recorder(){
    {std::lock_guard guard(control);quit=true;}
    wake.notify_one();
    if(writer.joinable())writer.join();
}
const char* Recorder::status() const noexcept {
    switch(phase.load()){
        case Phase::idle:return "idle";
        case Phase::recording:return "recording";
        case Phase::writing:return "writing";
        case Phase::saved:return "saved";
        default:return "failed";
    }
}
bool Recorder::request() noexcept {
    std::lock_guard guard(control);
    if(quit||phase==Phase::recording||phase==Phase::writing)return false;
    count=0;
    phase=Phase::recording;
    start=now_ns();
    wake.notify_one();
    return true;
}
void Recorder::push(const Event& e) noexcept {
    if(!active())return;
    // Sequentially consistent admission + writer count prevent the output
    // worker from consuming a partially initialized row at window close.
    ++writers;
    const auto begin=start.load();
    if(begin&&e.ns>=begin&&e.ns-begin<length){
        const auto index=count.fetch_add(1,std::memory_order_relaxed);
        if(index<buffer.size())buffer[size_t(index)]=e;
    }
    --writers;
}
void Recorder::run() noexcept {
    std::unique_lock guard(control);
    for(;;){
        wake.wait(guard,[this]{return quit||start.load();});
        const auto from=start.load();
        if(!from)return;
        const auto deadline=from+length;
        // A small delivery grace admits timestamped Submit results whose
        // post-submit handoff straddled the boundary. The window never grows.
        const auto finishAt=deadline+200'000'000ull;
        while(!quit){
            auto now=now_ns();
            if(now>=finishAt)break;
            wake.wait_for(guard,std::chrono::nanoseconds(finishAt-now),[this]{return quit;});
        }
        const auto until=(std::min)(now_ns(),deadline);
        const bool complete=until==deadline&&!quit;
        phase=Phase::writing;
        start=0;
        guard.unlock();
        while(writers.load())std::this_thread::yield();
        try{
            save(from,(std::max)(from+1,until),complete);
            phase=Phase::saved;
        }catch(...){phase=Phase::failed;}
        guard.lock();
        if(quit)return;
    }
}
void Recorder::save(Ns from,Ns until,bool complete){
    namespace fs=std::filesystem;
    fs::create_directories(directory);
    const auto stem="pairs-"+std::to_string(from);
    const auto final=directory/(stem+".tsv"),temp=directory/(stem+".partial");
    if(fs::exists(final)||fs::exists(temp))throw std::runtime_error("Timing output already exists");
    std::ofstream out;
    out.exceptions(std::ios::failbit|std::ios::badbit);
    out.imbue(std::locale::classic());
    out.open(temp,std::ios::binary);
    const auto recorded=count.load();
    const auto rows=(std::min)(recorded,Ns(buffer.size()));
    out<<"FLVR_PACING_V1\t"<<from<<'\t'<<until<<'\t'<<(recorded-rows)<<'\t'<<unsigned(complete)<<'\n'
       <<"kind\tns\trig\tprofile\tpresent\tupdate\teye\trenderer\twidth\theight\ta\tb\tc\td\te\n";
    for(Ns i=0;i<rows;++i){
        const auto& e=buffer[size_t(i)];
        const auto& f=e.id;
        out<<names[unsigned(e.kind)]<<'\t'<<e.ns<<'\t'<<f.rig<<'\t'<<f.profile<<'\t'<<f.present
           <<'\t'<<f.update<<'\t'<<f.eye<<'\t'<<f.renderer<<'\t'<<f.width<<'\t'<<f.height;
        for(const auto value:e.values)out<<'\t'<<value;
        out<<'\n';
    }
    out.close();
    fs::rename(temp,final);
}
} // namespace flvr::timing

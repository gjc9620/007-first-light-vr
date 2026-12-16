// SPDX-License-Identifier: GPL-3.0-or-later
#include "live_preview.hpp"
#include "native_queue.hpp"
#include "eye_density.hpp"
#include "owned_layout.hpp"
#include "source_witness.hpp"
#include "stereo_content.hpp"
#include "letterbox_policy.hpp"
#include "linear_eye.hpp"
#include "reference_meter.hpp"
#include "frame_trace.hpp"
#include "gpu_clock.hpp"
#ifdef FLVR_STEREO_EXPOSURE
#include "stereo_exposure.hpp"
#endif
#include "presentation_signal.hpp"
#include <openvr.h>
#include "openxr/session.hpp"
#include "openxr/menu.hpp"
#include <dxgi1_6.h>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <sstream>
#include <atomic>
#include <algorithm>
#include <chrono>
#include <deque>
#include <optional>

namespace flvr::preview {
using Microsoft::WRL::ComPtr;
namespace {
void check(HRESULT h,const char* what){if(FAILED(h))throw std::runtime_error(std::string(what)+" HRESULT "+std::to_string(h));}
struct Slot {
    enum Stage { Free, Ready, Sending, AwaitPose } stage=Free;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12GraphicsCommandList7> enhanced;
    std::unique_ptr<flvr::LinearEyeSlot> images;
    uint64_t fence{},xrReadFence{},generation{},serial{},update{};
    std::array<uint64_t,2> viewEpochs{};
    uint64_t rendererEpoch{};
    uint64_t appliedProfile{};
    HeadSample head{};
    std::array<vr::VRTextureBounds_t,2> bounds{};
    std::unique_ptr<flvr::witness::Slot> sample;
    flvr::witness::Stamp stamp{};
    night::Key nightKey{};
    uint64_t sampleFence{},timingFence{};
    timing::FrameId frame{};
    uint64_t drawBegin{},queued{};
};
struct Gpu {
    uint64_t densityBudget{balanced.pixels()};
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12Fence> fence,xrReadComplete;
    std::unique_ptr<flvr::PackedEyeConverter> converter;
    std::unique_ptr<flvr::witness::Sampler> sampler;
#ifdef FLVR_STEREO_EXPOSURE
    std::unique_ptr<flvr::StereoExposure> exposure;
    std::chrono::steady_clock::time_point previousExposure{};
#endif
    ReferenceMeter meter;
    std::unique_ptr<timing::GpuClock> clock;
    std::array<Slot,3> slots;
    uint64_t value{};
    Gpu(ID3D12CommandQueue* q,vr::IVRSystem* hmd,bool timingEnabled):queue(q){
        check(queue->GetDevice(IID_PPV_ARGS(&device)),"native queue device");
        ComPtr<IDXGIFactory4> factory;check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)),"DXGI factory");
        ComPtr<IDXGIAdapter1> adapter;
        if(hmd){
            int32_t adapterIndex=-1;hmd->GetDXGIOutputInfo(&adapterIndex);
            if(adapterIndex<0)throw std::runtime_error("Missing headset adapter");
            check(factory->EnumAdapters1(adapterIndex,&adapter),"OpenVR adapter");
        }else check(factory->EnumAdapterByLuid(device->GetAdapterLuid(),IID_PPV_ARGS(&adapter)),"OpenXR adapter");
        DXGI_ADAPTER_DESC1 desc{};check(adapter->GetDesc1(&desc),"DXGI adapter description");
        ComPtr<IDXGIAdapter3> adapter3;
        DXGI_QUERY_VIDEO_MEMORY_INFO memory{};
        if(SUCCEEDED(adapter.As(&adapter3)) && SUCCEEDED(adapter3->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&memory)))
            densityBudget=hmd?eye_pixel_budget(memory.Budget,memory.CurrentUsage):oxr::pixel_budget(memory.Budget,memory.CurrentUsage);
        const auto luid=device->GetAdapterLuid();
        if(luid.HighPart!=desc.AdapterLuid.HighPart||luid.LowPart!=desc.AdapterLuid.LowPart)throw std::runtime_error("Game and headset belong to different GPUs");
        check(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"stream fence");
        if(timingEnabled){
            try{clock=std::make_unique<timing::GpuClock>(q);}
            catch(...){clock.reset();} // CPU-only timing remains available.
        }
        converter=std::make_unique<flvr::PackedEyeConverter>(device.Get());
        sampler=std::make_unique<flvr::witness::Sampler>(device.Get());
#ifdef FLVR_STEREO_EXPOSURE
        exposure=std::make_unique<flvr::StereoExposure>(device.Get());
#endif
        D3D12_FEATURE_DATA_D3D12_OPTIONS12 opts{};
        const bool enhanced=SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS12,&opts,sizeof(opts)))&&opts.EnhancedBarriersSupported;
        for(auto& s:slots){
            check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&s.allocator)),"stream allocator");
            check(device->CreateCommandList(queue->GetDesc().NodeMask,D3D12_COMMAND_LIST_TYPE_DIRECT,s.allocator.Get(),nullptr,IID_PPV_ARGS(&s.list)),"stream list");
            check(s.list->Close(),"initial list close");
            if(enhanced)check(s.list.As(&s.enhanced),"enhanced graphics list");
            s.images=std::make_unique<flvr::LinearEyeSlot>(device.Get());
            s.sample=std::make_unique<flvr::witness::Slot>(device.Get());
        }
    }
    uint64_t signal(){check(queue->Signal(fence.Get(),++value),"retirement signal");return value;}
    void drain(){
        const auto last=signal();
        check(fence->SetEventOnCompletion(last,nullptr),"drain stream");
        if(xrReadComplete&&xrReadValue)
            check(xrReadComplete->SetEventOnCompletion(xrReadValue,nullptr),"drain OpenXR reads");
    }
    uint64_t xrReadValue{};
    bool splitQueues() const noexcept{return bool(xrReadComplete);}
    void record(Slot& s,const std::array<ID3D12Resource*,2>& colors,const std::array<int,2>& layouts,bool witness,
                const ReferenceFrame& reference,screen::Stamp stamp,const CameraProfile* profile,uint64_t completed,
                bool convert,bool timed,std::array<UINT,2> meterInset,float nightScale){
        check(s.allocator->Reset(),"reset allocator");check(s.list->Reset(s.allocator.Get(),nullptr),"reset list");
        const auto index=static_cast<unsigned>(&s-slots.data());
        auto* timer=convert&&timed?clock.get():nullptr;
        const bool compatible=profile&&s.enhanced&&witness&&std::abs(profile->sourceAspect-profile->rasterAspect)<.001f;
        const bool measuring=meter.begin(queue.Get(),reference,stamp,profile?profile->token:0,
                                         profile?profile->verticalFovDegrees:0,compatible,completed);
        try{
            if(!convert)converter->prepare(*s.images,colors);
            if(timer)timer->mark(s.list.Get(),index,0);
            flvr::gpu::sample_owned_layouts(s.enhanced.Get(),colors,layouts,true,measuring);
            if(witness)sampler->record(s.list.Get(),*s.sample,colors);
            if(timer)timer->mark(s.list.Get(),index,1);
            ID3D12Resource* gain{};
#ifdef FLVR_STEREO_EXPOSURE
            const auto now=std::chrono::steady_clock::now();
            const float dt=previousExposure.time_since_epoch().count()?std::chrono::duration<float>(now-previousExposure).count():0.f;
            gain=exposure->record(s.list.Get(),index,colors,dt,0.f,meterInset);
            previousExposure=now;
#endif
            if(timer)timer->mark(s.list.Get(),index,2);
            if(measuring)meter.record(s.list.Get(),index,colors,gain);
            if(timer)timer->mark(s.list.Get(),index,3);
            if(convert)converter->record(s.list.Get(),*s.images,colors,gain,reference.stereoScale(reference.enabled?meter.multiplier():nightScale));
            flvr::gpu::sample_owned_layouts(s.enhanced.Get(),colors,layouts,false,measuring);
            if(timer){timer->mark(s.list.Get(),index,4);timer->resolve(s.list.Get(),index);}
        }catch(...){s.list->Close();meter.finish(index,0);throw;}
        try{
            check(s.list->Close(),"finish conversion");
            ID3D12CommandList* cmds[]{s.list.Get()};queue->ExecuteCommandLists(1,cmds);
            s.fence=signal();
        }catch(...){meter.finish(index,0);throw;}
        meter.finish(index,s.fence);
        s.sampleFence=witness?s.fence:0;
        s.timingFence=timer?s.fence:0;
    }
};
}
struct Stream::Impl {
    std::unique_ptr<timing::Recorder> trace;
    void notice(timing::Kind kind) noexcept {
        if(trace&&trace->active())trace->push({kind,timing::now_ns()});
    }
    mutable std::mutex lock;
    std::condition_variable cv;
    std::thread worker;
    std::atomic_uint64_t selected{},lastAcceptedAt{},skipped{};
    bool stopping{},session{},failed{};
    ComPtr<ID3D12CommandQueue> published,native;
    std::unique_ptr<Gpu> gpu;
    Slot* outstanding{};
    std::string info="idle";
    uint64_t sessionEpoch{},ingested{},accepted{},lastInputSerial{},acceptedSerial{},acceptedUpdate{},acceptedGeneration{};
    uint64_t revision{},sessionRevision{};
    std::optional<HeadsetOptics> optics;
    std::optional<CameraProfile> projection;
    OpticalExtent sizes{};
    bool alignMeter{};
    uint64_t nextProfile{};
    std::optional<uint64_t> initialDensityBudget;
    std::optional<flvr::witness::Reading> previous;
    StereoContent content;
    night::Controller nightMeter;
    letterbox::Routing routing;
    uint64_t comparable{},bothNew{},acceptedNew{},leftNew{},rightNew{},lastNewSerial{},lastNewRenderEpoch{};
    using Key=std::pair<uint64_t,uint64_t>;
    std::deque<Key> unpairedSamples,unpairedAccepts;
    void correlate(std::deque<Key>& pending,std::deque<Key>& other,Key id){
        const auto it=std::find(other.begin(),other.end(),id);
        if(it!=other.end()){++acceptedNew;other.erase(it);return;}
        if(pending.size()>=64)pending.pop_front();pending.push_back(id);
    }
    void collect(){
        if(!gpu)return;
        const auto complete=gpu->fence->GetCompletedValue();
        if(complete==UINT64_MAX)throw std::runtime_error("Device removed during source sampling");
        std::array<Slot*,3> done{};size_t count{};
        for(auto& s:gpu->slots){
            if(s.sampleFence&&s.sampleFence<=complete)done[count++]=&s;
            if(s.timingFence&&s.timingFence<=complete){
                const auto slot=static_cast<unsigned>(&s-gpu->slots.data());
                const auto stamps=gpu->clock->read_ns(slot);
                if(stamps.back())trace->push({timing::Kind::gpu,timing::now_ns(),s.frame,stamps});
                s.timingFence=0;
            }
        }
        std::sort(done.begin(),done.begin()+count,[](const Slot* a,const Slot* b){return a->serial<b->serial;});
        for(size_t i=0;i<count;++i){
            auto& s=*done[i];flvr::witness::Reading r{s.stamp,s.sample->read_after_fence()};s.sampleFence=0;
            const auto now=GetTickCount64();
            if(s.nightKey.valid()&&routing.allows(s.serial)&&s.generation==selected.load())
                nightMeter.remember(s.nightKey,s.serial,s.stamp.sampledAt,r.values);
            Continuation next{};
            if(previous){
                const auto d=flvr::witness::compare(*previous,r);
                const auto& a=previous->stamp;
                const auto& b=r.stamp;
                if(openXR && d.both() && b.camera && b.camera==a.camera && b.profile && b.profile==a.profile &&
                   routing.allows(a.serial) && a.observedUpdate && b.observedUpdate==a.observedUpdate+1 &&
                   b.sampledAt>=a.sampledAt && now-b.sampledAt<=100)
                    next={b.serial,b.fullPrimary,b.sampledAt-a.sampledAt,true};
                comparable+=d.comparable;leftNew+=d.changed[0];rightNew+=d.changed[1];bothNew+=d.both();
                if(d.both()){lastNewSerial=r.stamp.serial;lastNewRenderEpoch=r.stamp.viewEpochs[0];correlate(unpairedSamples,unpairedAccepts,{r.stamp.rig,r.stamp.serial});}
            }
            if(s.generation==selected.load() && (!s.appliedProfile || (projection && s.appliedProfile==projection->token)))
                content.observe(r.values,now,next);
            previous=std::move(r);
        }
    }
    unsigned vrLeft{},vrRight{},missingPose{};
    unsigned initAttempts{},opens{},resumes{},retryMs{},lastInitError{};
    HANDLE gate{};
    PTP_TIMER timer{};
    Impl() {
        gate=CreateEventW(nullptr,TRUE,FALSE,flvr::presentation_event_name(GetCurrentProcessId()).c_str());
        if(!gate)throw std::runtime_error("Could not create the theatre handoff event");
        timer=CreateThreadpoolTimer([](PTP_CALLBACK_INSTANCE,void* p,PTP_TIMER){
            auto& self=*static_cast<Impl*>(p);
            std::lock_guard g(self.lock);
            if(GetTickCount64()-self.lastAcceptedAt.load()>300)ResetEvent(self.gate);
        },this,nullptr);
        if(!timer){CloseHandle(gate);throw std::runtime_error("Could not create the stale-frame timer");}
        FILETIME due{};LARGE_INTEGER relative{};relative.QuadPart=-500000;
        due.dwLowDateTime=relative.LowPart;due.dwHighDateTime=relative.HighPart;
        SetThreadpoolTimer(timer,&due,50,0);
    }
    ~Impl(){
        stop();
        SetThreadpoolTimer(timer,nullptr,0,0);WaitForThreadpoolTimerCallbacks(timer,TRUE);CloseThreadpoolTimer(timer);
        ResetEvent(gate);CloseHandle(gate);
    }
    void stop(){
        {std::lock_guard g(lock);selected=0;ResetEvent(gate);stopping=true;}
        stopXR.request_stop();
        cv.notify_one();if(worker.joinable())worker.join();
    }
    void select(uint64_t gen){
        std::lock_guard g(lock);if(stopping||gen==selected.load())return;
        if(!gen)notice(timing::Kind::theatre);
        ++revision;selected=gen;lastInputSerial=0;lastAcceptedAt=0;failed=false;ResetEvent(gate);
        previous.reset();unpairedSamples.clear();unpairedAccepts.clear();
        content={};routing={};nightMeter.reset();
        if(openXR){menu.reset();wantMenu=true;}
        optics.reset();projection.reset();
        if(gpu)for(auto& s:gpu->slots)if(s.stage==Slot::Ready)s.stage=Slot::Free;
        if(!openXR&&gen&&!worker.joinable())worker=std::thread([this]{run();});
        cv.notify_one();
    }
    void retire(){
        if(!outstanding)return;
        outstanding->fence=gpu->signal();outstanding->stage=Slot::Free;outstanding=nullptr;
    }
    #include "openxr/worker.inl"
    void run()noexcept{
        // OpenVR and all wait/submit/clear calls stay on this worker.
        vr::IVRSystem* system{};unsigned consecutiveInitFailures{};
        for(;;){
            ComPtr<ID3D12CommandQueue> q;uint64_t epoch{},ticket{};
            {std::unique_lock g(lock);cv.wait(g,[&]{return stopping||(selected&&native&&!failed);});
             if(stopping)break;q=native;epoch=selected;ticket=revision;info="starting OpenVR";}
            vr::IVRCompositor* comp{};bool retryInitialization=false;
            try{
                if(!system){
                    {std::lock_guard g(lock);++initAttempts;retryMs=0;}
                    vr::EVRInitError err{};
                    system=vr::VR_Init(&err,vr::VRApplication_Scene);

                    if(!system){
                        retryInitialization=(err>=vr::VRInitError_IPC_ServerInitFailed&&err<=vr::VRInitError_IPC_NamespaceUnavailable)||
                            err==vr::VRInitError_Init_Retry||err==vr::VRInitError_Init_HmdNotFound||err==vr::VRInitError_Init_HmdNotFoundPresenceFailed;
                        {std::lock_guard g(lock);lastInitError=unsigned(err);}
                        throw std::runtime_error(std::string("VR_Init ")+std::to_string(int(err))+" "+vr::VR_GetVRInitErrorAsEnglishDescription(err));
                    }
                    consecutiveInitFailures=0;{std::lock_guard g(lock);++opens;lastInitError=0;}
                }else{std::lock_guard g(lock);++resumes;}
                auto* sys=system;comp=vr::VRCompositor();if(!comp)throw std::runtime_error("No OpenVR compositor");
                auto resources=std::make_unique<Gpu>(q.Get(),sys,trace!=nullptr);
                std::optional<HeadsetOptics> currentOptics;
#ifdef FLVR_HEADSET_PROJECTION
                currentOptics.emplace();
                if(!read_optics(*sys,*currentOptics))throw std::runtime_error("OpenVR raw eye frustum and projection matrix disagree");
                auto opticsCheckedAt=std::chrono::steady_clock::now();
#endif
                char name[128]{};sys->GetStringTrackedDeviceProperty(0,vr::Prop_SerialNumber_String,name,sizeof(name));
                {std::lock_guard g(lock);if(!initialDensityBudget)initialDensityBudget=resources->densityBudget;gpu=std::move(resources);optics=currentOptics;projection.reset();sessionEpoch=epoch;sessionRevision=ticket;session=true;info=std::string("ready HMD ")+name;}
                bool submittedScene=false;
                for(;;){
                    {
                        std::unique_lock g(lock);cv.wait(g,[&]{
                            if(stopping||revision!=ticket||failed)return true;
                            for(auto& s:gpu->slots)if(s.stage==Slot::Ready&&s.generation==epoch)return true;
                            return false;
                        });
                        if(stopping||revision!=ticket||failed)break;
                    }
                    vr::TrackedDevicePose_t pose{};
                    const auto poseBegin=trace?timing::now_ns():0;
                    const auto poseErr=comp->WaitGetPoses(&pose,1,nullptr,0);
                    const auto poseEnd=trace?timing::now_ns():0;
                    if(poseErr==vr::VRCompositorError_DoNotHaveFocus){
                        notice(timing::Kind::error);
                        ResetEvent(gate);comp->ClearLastSubmittedFrame();std::unique_lock g(lock);retire();
                        cv.wait_for(g,std::chrono::milliseconds(100),[&]{return stopping||revision!=ticket;});continue;
                    }
                    if(poseErr!=vr::VRCompositorError_None)throw std::runtime_error("WaitGetPoses "+std::to_string(int(poseErr)));
#ifdef FLVR_HEADSET_PROJECTION
                    if(std::chrono::steady_clock::now()-opticsCheckedAt>=std::chrono::seconds(1)){
                        opticsCheckedAt=std::chrono::steady_clock::now();HeadsetOptics fresh;
                        if(!read_optics(*sys,fresh))throw std::runtime_error("Invalid changed headset optics");
                        if(!same_optics(*currentOptics,fresh)){
                            std::lock_guard g(lock);currentOptics=fresh;optics=fresh;projection.reset();ResetEvent(gate);
                            for(auto& s:gpu->slots)if(s.stage==Slot::Ready)s.stage=Slot::Free;
                            continue;
                        }
                    }
#endif
                    Slot* chosen{};
                    bool deferToTheatre=false;
                    {
                        std::lock_guard g(lock);retire();if(revision!=ticket||stopping||failed)break;collect();
                        if(!pose.bPoseIsValid||!pose.bDeviceIsConnected){++missingPose;notice(timing::Kind::error);ResetEvent(gate);continue;}
                        for(auto& s:gpu->slots)if(s.stage==Slot::Ready&&s.generation==epoch&&(!chosen||s.serial>chosen->serial))chosen=&s;
                        if(!chosen)continue;
                        for(auto& s:gpu->slots)if(&s!=chosen&&s.stage==Slot::Ready)s.stage=Slot::Free;
                        deferToTheatre=!content.active()||!routing.allows(chosen->serial);
                        if(deferToTheatre){chosen->stage=Slot::Free;ResetEvent(gate);notice(timing::Kind::theatre);}
                        else chosen->stage=Slot::Sending;
                    }
                    if(deferToTheatre) {
                        if(submittedScene){comp->ClearLastSubmittedFrame();submittedScene=false;}
                        continue;
                    }
                    unsigned codes[2]{UINT_MAX,UINT_MAX};
                    const auto submitStart=trace?timing::now_ns():0;
                    for(int i=0;i<2;++i){
                        vr::D3D12TextureData_t tex{chosen->images->output(i),q.Get(),q->GetDesc().NodeMask};
                        vr::Texture_t image{&tex,vr::TextureType_DirectX12,vr::ColorSpace_Linear};
                        codes[i]=unsigned(comp->Submit(static_cast<vr::EVREye>(i),&image,chosen->appliedProfile?&chosen->bounds[i]:nullptr));
                        if(codes[i])break;
                    }
                    const auto submitted=trace?timing::now_ns():0;
                    const bool recover=codes[0]==vr::VRCompositorError_DoNotHaveFocus||codes[1]==vr::VRCompositorError_DoNotHaveFocus||
                                       codes[0]==vr::VRCompositorError_AlreadySubmitted||codes[1]==vr::VRCompositorError_AlreadySubmitted;
                    if(!codes[0]&&!codes[1]){comp->PostPresentHandoff();submittedScene=true;}
                    if(recover)comp->ClearLastSubmittedFrame();
                    {
                        std::unique_lock g(lock);chosen->stage=Slot::AwaitPose;outstanding=chosen;
                        vrLeft=codes[0];vrRight=codes[1];
                        if(recover){notice(timing::Kind::error);ResetEvent(gate);retire();cv.wait_for(g,std::chrono::milliseconds(100),[&]{return stopping||revision!=ticket;});continue;}
                        if(vrLeft||vrRight){ResetEvent(gate);throw std::runtime_error("OpenVR Submit "+std::to_string(vrLeft)+"/"+std::to_string(vrRight));}
                        if(!stopping&&revision==ticket&&routing.allows(chosen->serial)&&(!chosen->appliedProfile||(projection&&projection->token==chosen->appliedProfile))){
                            if(trace)trace->push({timing::Kind::accepted,submitted,chosen->frame,
                                {chosen->drawBegin,chosen->queued,poseBegin,poseEnd,submitStart}});
                            ++accepted;acceptedSerial=chosen->serial;acceptedUpdate=chosen->update;acceptedGeneration=chosen->generation;
                            if(chosen->viewEpochs[0])correlate(unpairedAccepts,unpairedSamples,{chosen->generation,chosen->serial});
                            lastAcceptedAt=GetTickCount64();SetEvent(gate);
                        }
                    }
                }
            }catch(const std::exception& e){notice(timing::Kind::error);std::lock_guard g(lock);info=e.what();failed=!retryInitialization&&revision==ticket;ResetEvent(gate);}
            if(comp)comp->ClearLastSubmittedFrame();
            std::unique_ptr<Gpu> retired;
            {std::lock_guard g(lock);session=false;sessionEpoch=0;ResetEvent(gate);if(gpu){
                try{retire();}catch(const std::exception& e){info=e.what();failed=true;}
                retired=std::move(gpu);outstanding=nullptr;
            }}
            if(retired){try{retired->drain();}catch(const std::exception& e){std::lock_guard g(lock);info=e.what();failed=true;}}
            if(retryInitialization){
                const auto backoff=std::chrono::milliseconds(250u<<std::min(consecutiveInitFailures++,5u));
                std::unique_lock g(lock);retryMs=static_cast<unsigned>(backoff.count());
                cv.wait_for(g,backoff,[&]{return stopping||revision!=ticket;});retryMs=0;
            }else{std::lock_guard g(lock);if(!selected&&!failed&&!stopping)info="parked in theatre";}
        }
        if(system)vr::VR_Shutdown();
    }
    bool offer(ID3D12CommandQueue* q,const std::array<ID3D12Resource*,2>& eyes,const std::array<int,2>& layouts,
               uint64_t epoch,uint64_t serial,uint64_t update,std::array<uint64_t,2> views,uint64_t rendererEpoch,uint64_t opticsToken,
               const ReferenceFrame& reference,uint64_t drawBegin){
        if(!q||!epoch||!serial||selected!=epoch)return false;
        const auto offerBegin=trace?timing::now_ns():0;
        std::unique_lock g(lock,std::try_to_lock);if(!g){++skipped;notice(timing::Kind::skipped);return false;}
        const auto locked=trace?timing::now_ns():0;
        if(stopping||selected!=epoch||failed||!eyes[0]||!eyes[1]||eyes[0]==eyes[1]||
           !flvr::gpu::sampleable_eye_layout(layouts[0])||!flvr::gpu::sampleable_eye_layout(layouts[1]))return false;
        try{
            if(!native){native=flvr::gpu::native_direct_queue(q);published=q;cv.notify_one();return false;}
            if(q!=published.Get()||!gpu||!session||sessionEpoch!=epoch||sessionRevision!=revision||serial<=lastInputSerial)return false;
            auto expected=eyes[0]->GetDesc();
#ifdef FLVR_HEADSET_PROJECTION
            if(!projection||!opticsToken||opticsToken!=projection->token||!expected.Height||
               std::abs(float(expected.Width)/expected.Height-projection->rasterAspect)>.001f)return false;
#else
            opticsToken=0;
#endif
            for(auto* r:eyes){
                auto d=r->GetDesc();if(d.MipLevels!=1||d.DepthOrArraySize!=1||d.SampleDesc.Count!=1||
                   d.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D||d.Format!=DXGI_FORMAT_R11G11B10_FLOAT||
                   d.Width!=expected.Width||d.Height!=expected.Height||(d.Flags&D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE))return false;
            }
            const auto completed=gpu->fence->GetCompletedValue();
            if(completed==UINT64_MAX)throw std::runtime_error("Game GPU removed");
            const auto consumed=gpu->splitQueues()?gpu->xrReadComplete->GetCompletedValue():0;
            if(consumed==UINT64_MAX)throw std::runtime_error("OpenXR GPU removed");
            Slot* chosen{};
            for(auto& s:gpu->slots){
                if(s.stage==Slot::Free&&s.fence<=completed&&s.xrReadFence<=consumed){
                    chosen=&s;
                    break;
                }
            }
            if(!chosen){++skipped;notice(timing::Kind::skipped);return false;}
            if((layouts[0]==8||layouts[1]==8)&&!chosen->enhanced)return false;
            if(chosen->sampleFence||chosen->timingFence)collect();
            const bool witnessed=views[0]&&views[0]==views[1]&&(views[0]==rendererEpoch||rendererEpoch==views[0]+1);
            // The XR worker can never present these serials. Keep native
            // samples and exposure current but avoid both full-size draws.
            const bool convert=!openXR||routing.allows(serial);
            const auto sampledAt=openXR?GetTickCount64():0;
            const auto& request=reference.nightRequest;
            night::Key key{};
            if(openXR&&convert&&witnessed&&!reference.nightStereo&&request.scene&&content.active())
                key={epoch,reference.camera,opticsToken,request.surface,request.scene,
                     {reinterpret_cast<uintptr_t>(eyes[0]),reinterpret_cast<uintptr_t>(eyes[1])}};
            chosen->nightKey=request.sample==serial?key:night::Key{};
            const float nightScale=nightMeter.update(key,request.primary,serial,sampledAt);
            const auto recordBegin=trace?timing::now_ns():0;
            gpu->record(*chosen,eyes,layouts,witnessed,reference,{epoch,views[0],serial},
                        projection?&*projection:nullptr,completed,convert,trace&&trace->active(),
                        alignMeter?sizes.meter_inset({UINT(expected.Width),expected.Height}):std::array<UINT,2>{},nightScale);
            if(convert&&trace){
                chosen->queued=timing::now_ns();
                chosen->drawBegin=drawBegin?drawBegin:offerBegin;
                chosen->frame={epoch,opticsToken,serial,update,views[0],rendererEpoch,expected.Width,expected.Height};
                trace->push({timing::Kind::offered,chosen->queued,chosen->frame,
                             {chosen->drawBegin,offerBegin,locked,recordBegin,0}});
            }
            chosen->generation=epoch;chosen->serial=serial;chosen->update=update;
            chosen->viewEpochs=views;chosen->rendererEpoch=rendererEpoch;
            chosen->head=reference.head;
            chosen->appliedProfile=opticsToken;if(opticsToken)chosen->bounds=projection->bounds;
            chosen->stamp={{reinterpret_cast<uintptr_t>(eyes[0]),reinterpret_cast<uintptr_t>(eyes[1])},
                           views,rendererEpoch,epoch,serial,update,reference.camera,opticsToken,sampledAt,reference.fullPrimarySerial};
            lastInputSerial=serial;
            if(!convert){
                // Remain Free, fenced against reuse. A late release must
                // never select the previous contents of this slot.
                ++xrBypassedConversions;notice(timing::Kind::theatre);return true;
            }
            chosen->stage=Slot::Ready;
            ++ingested;cv.notify_one();return true;
        }catch(const std::exception& e){notice(timing::Kind::error);failed=true;info=e.what();ResetEvent(gate);cv.notify_one();return false;}
    }
};
Stream::Stream():state_(std::make_unique<Impl>()){}
Stream::~Stream()=default;
void Stream::use_openxr(RenderResolution resolution){
    state_->xrResolution=resolution;
    state_->openXR=true;
}
void Stream::show_hud(bool visible){state_->xrHud.store(visible);}
bool Stream::prepare_eye_queue(ID3D12CommandQueue* queue){
    auto& s=*state_;
    std::unique_lock guard(s.lock,std::try_to_lock);
    if(!guard||!s.openXR||s.stopping||!queue)return false;
    if(s.native)return queue==s.published.Get();
    try{
        s.native=flvr::gpu::native_direct_queue(queue);
        s.published=queue;
        return true;
    }catch(const std::exception& e){
        s.info=std::string("Eye queue unavailable: ")+e.what();
        return false;
    }
}
bool Stream::needs_primary() const {
    auto& s=*state_;
    std::unique_lock guard(s.lock,std::try_to_lock);
    // Leave the render thread free to do DXGI validation outside the
    // stream lock. The producer checks demand again before copying.
    return !guard||(!s.stopping&&s.needsPrimaryLocked());
}
void Stream::primary(const ReferenceFrame& frame,uint64_t serial){state_->primary(frame,serial);}
void Stream::select(uint64_t gen){state_->select(gen);}
bool Stream::letterbox_theatre(uint64_t generation,uint64_t serial,bool enabled) {
    auto& s=*state_;
    std::lock_guard guard(s.lock);
    if(s.stopping || !s.routing.change(s.selected.load(),generation,serial,enabled))return false;
    ResetEvent(s.gate);
    s.nightMeter.reset();
    // The worker owns OpenVR. Keep collecting native source samples during
    // video playback so a return to gameplay needs no new headset session.
    return true;
}
bool Stream::configure_timing(const std::filesystem::path& directory) noexcept {
    auto& s=*state_;
    try{
        std::lock_guard guard(s.lock);
        if(s.stopping||s.worker.joinable()||s.trace)return false;
        s.trace=std::make_unique<timing::Recorder>(directory);
        return true;
    }catch(...){return false;}
}
bool Stream::begin_timing() noexcept {return state_->trace&&state_->trace->request();}
void Stream::timing_present(uint64_t serial,uint64_t drawBeginNs) noexcept {
    auto& s=*state_;
    if(s.trace&&drawBeginNs)s.trace->push({timing::Kind::present,drawBeginNs,{0,0,serial}});
}
void Stream::timing_error() noexcept {state_->notice(timing::Kind::error);}
bool Stream::camera_profile(float targetAspect,CameraProfile& out,float actualAspect,OpticalExtent* sizes,bool alignMeter){
    auto& s=*state_;std::lock_guard g(s.lock);
    if(!s.optics||!s.session||s.stopping||s.failed||!s.selected||s.sessionRevision!=s.revision)return false;
    if(actualAspect==0.f)actualAspect=targetAspect;
    if(!s.projection||std::abs(targetAspect-s.projection->rasterAspect)>1.e-5f||std::abs(actualAspect-s.projection->sourceAspect)>1.e-5f){
        CameraProfile fresh;if(!make_profile(*s.optics,targetAspect,actualAspect,fresh))return false;
        fresh.availableEyePixels=*s.initialDensityBudget;
        if(s.openXR){
            const auto size=oxr::extent(*s.optics,fresh.availableEyePixels);
            s.sizes={size,size};
        }else s.sizes=optical_extent(*s.optics,fresh.availableEyePixels);
        fresh.token=++s.nextProfile;s.projection=fresh;s.content={};ResetEvent(s.gate);
        for(auto& slot:s.gpu->slots)if(slot.stage==Slot::Ready)slot.stage=Slot::Free;
    }
    s.alignMeter=alignMeter;
    if(sizes)*sizes=s.sizes;
    out=*s.projection;
    if(s.openXR){
        if(!s.tracked.valid())return false;
        out.head=s.tracked;
        for(auto& transform:out.eyeToHead)out.head.relative.apply(transform.m);
    }
    return true;
}
void Stream::stop(){state_->stop();}
bool Stream::offer(ID3D12CommandQueue* q,std::array<ID3D12Resource*,2> colors,std::array<int,2> layouts,uint64_t gen,uint64_t serial,uint64_t update,
                   std::array<uint64_t,2> viewEpochs,uint64_t rendererEpoch,uint64_t appliedProfile,const ReferenceFrame& reference,uint64_t drawBegin){
    return state_->offer(q,colors,layouts,gen,serial,update,viewEpochs,rendererEpoch,appliedProfile,reference,drawBegin);
}
bool Stream::failed(uint64_t generation) const {
    auto& s=*state_;std::lock_guard guard(s.lock);
    return generation && s.selected==generation && s.failed;
}
std::string Stream::status() const {
    auto& s=*state_;std::lock_guard g(s.lock);std::ostringstream out;
    out<<"live "<<s.info<<" selected="<<s.selected.load()<<" conversions="<<s.ingested<<" acceptedPairs="<<s.accepted
       <<" lastAcceptedGeneration="<<s.acceptedGeneration<<" lastPresentSerial="<<s.acceptedSerial
       <<" lastObservedGameUpdate="<<s.acceptedUpdate<<" lastEVRCompositorErrors="<<s.vrLeft<<"/"<<s.vrRight
       <<" missingPose="<<s.missingPose<<" busy="<<s.skipped.load()<<" liveSignal="<<(WaitForSingleObject(s.gate,0)==WAIT_OBJECT_0)
       <<" consecutiveSourceWindows="<<s.comparable<<" changedSourceEyes="<<s.leftNew<<"/"<<s.rightNew
       <<" bothSourcesChangedInOneEpoch="<<s.bothNew<<" acceptedWithBothNewSources="<<s.acceptedNew
       <<" lastConfirmedPresentSerial="<<s.lastNewSerial<<" lastConfirmedViewEpoch="<<s.lastNewRenderEpoch;
    if(s.openXR)out<<" xrSplitQueues="<<(s.gpu&&s.gpu->splitQueues())<<" xrPrimary="<<s.quadSerial<<" xrMenuSkipped="<<s.menuSkipped<<" xrMenuFrames="<<s.quadFrames<<" xrRecenters="<<s.xrManualCenters<<" xrRepeats="<<s.repeatFrames
          <<" xrNoLayer="<<s.xrIdle<<" xrPeriodNs="<<s.xrPeriod<<" xrSource="<<s.sourceWidth<<"x"<<s.sourceHeight
          <<" xrBypassedConversions="<<s.xrBypassedConversions;
    if(s.openXR){
        const auto& sample=s.lastRenderedHead;
        const auto& h=sample.relative;
        out<<" xrHudFrames="<<s.xrHudFrames<<" xrHeadSample="<<sample.sample<<" xrOrigin="<<sample.origin
           <<" xrXYZ="<<h.tx<<","<<h.ty<<","<<h.tz
           <<" xrQuat="<<h.x<<","<<h.y<<","<<h.z<<","<<h.w;
    }
    if(s.trace)out<<" pacingTrace="<<s.trace->status()<<" gpuMarkers="<<bool(s.gpu&&s.gpu->clock);
    if(s.openXR)out<<" xrNightMatchedPresent="<<s.nightMeter.matched()<<" xrNightEV="<<s.nightMeter.stops();
    out<<" letterboxTheatre="<<s.routing.hold;
    out<<" stereoContent="<<s.content.active()<<" differentGridSamples="<<s.content.differing;
    out<<" vrInitAttempts="<<s.initAttempts<<" vrSessionOpens="<<s.opens<<" vrSessionResumes="<<s.resumes
       <<" lastInitError="<<s.lastInitError<<" initRetryMs="<<s.retryMs;
#ifdef FLVR_STEREO_EXPOSURE
    out<<" sharedExposure=GPU";
    if(s.gpu)s.gpu->meter.describe(out);
#else
    out<<" sharedExposure=off";
#endif
    if(s.projection){const auto& p=*s.projection;out<<" projectionProfile="<<p.token<<" sourceVFovDegrees="<<p.verticalFovDegrees
        <<" cameraAspect="<<p.sourceAspect<<" rasterAspect="<<p.rasterAspect<<" recommendedSymmetricSource="<<p.recommendedSourceWidth<<"x"<<p.recommendedSourceHeight;
        for(unsigned i=0;i<2;++i){auto b=p.bounds[i];out<<" uv"<<i<<"="<<b.uMin<<","<<b.vMin<<","<<b.uMax<<","<<b.vMax;}}
    return out.str();
}
}

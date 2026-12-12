// SPDX-License-Identifier: GPL-3.0-or-later
#include "reference_meter.hpp"
#include "live_meter/meter.hpp"
#include "native_queue.hpp"
#include <chrono>
#include <cstring>
#include <utility>

namespace flvr::preview {
using Microsoft::WRL::ComPtr;
namespace {
void require(HRESULT hr){
    if(FAILED(hr))throw std::runtime_error("SDR meter resource unavailable");
}
}
struct ReferenceMeter::Resources {
    ComPtr<ID3D12Device> device;
    ComPtr<IUnknown> producerId;
    screen::Meter primary;
    std::unique_ptr<meter::FixedMeter> estimator;
    std::array<ComPtr<ID3D12Resource>,3> results;
    Resources(ID3D12CommandQueue* producer,ID3D12CommandQueue* consumer):primary(producer,consumer){
        require(producer->QueryInterface(IID_PPV_ARGS(&producerId)));
        require(consumer->GetDevice(IID_PPV_ARGS(&device)));
        estimator=std::make_unique<meter::FixedMeter>(device.Get(),unsigned(results.size()));
        D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width=D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;
        desc.Height=desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
        desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        for(auto& r:results)require(device->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&desc,
                                    D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&r)));
    }
    void copy(ID3D12GraphicsCommandList* list,unsigned index){
        auto* texture=estimator->output(index);
        D3D12_RESOURCE_BARRIER b{};
        b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition={texture,0,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_SOURCE};
        list->ResourceBarrier(1,&b);
        D3D12_TEXTURE_COPY_LOCATION src{},dst{};
        src.pResource=texture;src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.pResource=results[index].Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        dst.PlacedFootprint.Footprint={DXGI_FORMAT_R32G32B32A32_FLOAT,1,1,1,D3D12_TEXTURE_DATA_PITCH_ALIGNMENT};
        list->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
        std::swap(b.Transition.StateBefore,b.Transition.StateAfter);
        list->ResourceBarrier(1,&b);
    }
    MeterReading read(unsigned slot){
        auto& r=results[slot];
        MeterReading value{};
        D3D12_RANGE range{0,sizeof(value)},empty{};
        void* memory{};
        require(r->Map(0,&range,&memory));
        std::memcpy(&value,memory,sizeof(value));
        r->Unmap(0,&empty);
        return value;
    }
};
ReferenceMeter::ReferenceMeter()=default;
ReferenceMeter::~ReferenceMeter()=default;

void ReferenceMeter::reset() noexcept {
    control.reset();tickets={};scale=1.f;lastFov=0;lastEpoch=0;aspect=0;
}
void ReferenceMeter::disable() noexcept {
    fault=true;reset();
    if(resources)resources->primary.try_retire();
}
void ReferenceMeter::poll(uint64_t completed,uint64_t now){
    for(;;){
        unsigned i=unsigned(tickets.size());
        for(unsigned j=0;j<tickets.size();++j){
            const auto f=tickets[j].fence;
            if(f&&f<=completed&&(i==tickets.size()||f<tickets[i].fence))i=j;
        }
        if(i==tickets.size())break;
        const auto t=std::exchange(tickets[i],Ticket{});
        if(control.observe(t.serial,t.ms,now,resources->read(i)))++accepted;
        else ++rejected;
    }
}
bool ReferenceMeter::begin(ID3D12CommandQueue* eyeQueue,const ReferenceFrame& frame,screen::Stamp stamp,
                           uint64_t profile,float vfov,bool compatible,uint64_t completed) noexcept {
    copied=false;
    enabled=frame.enabled;
    if(!enabled||fault){reset();return false;}
    const auto now=GetTickCount64();
    if(generation!=stamp.generation||camera!=frame.camera||optics!=profile||stamp.epoch<=lastEpoch){
        reset();generation=stamp.generation;camera=frame.camera;optics=profile;
    }
    lastEpoch=stamp.epoch;
    if(!compatible||!camera||!profile||!stamp.epoch||!std::isfinite(vfov)||vfov<=0){
        if(frame.requested){++requested;++ineligible;}
        reset();return false;
    }
    try{
        poll(completed,now);
        scale=control.tick(now);
        if(!frame.requested)return false;
        ++requested;
        if(!frame.usable(stamp.generation,stamp.epoch,stamp.present,now)){
            ++ineligible;reset();return false;
        }
        if(lastFov&&(std::abs(lastFov-frame.view.vfov)>8.f||std::abs(aspect-frame.view.aspect)>.01f))reset();
        lastFov=frame.view.vfov;aspect=frame.view.aspect;eyeFov=vfov;
        auto producer=gpu::native_direct_queue(frame.queue);
        ComPtr<IUnknown> identity;
        require(producer.As(&identity));
        if(building.valid()){
            if(building.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;
            resources=building.get();
        }
        // A swapchain can be recreated on a new DIRECT queue during the same
        // headset session. Retire without waiting or retaining old readings.
        if(resources&&(retiring||identity.Get()!=resources->producerId.Get())){
            reset();retiring=true;
            if(!resources->primary.try_retire())return false;
        }
        if(!resources||retiring){
            retiring=false;
            building=std::async(std::launch::async,
                [old=std::move(resources),a=std::move(producer),b=gpu::native_direct_queue(eyeQueue)]() mutable {
                    old.reset();
                    return std::make_unique<Resources>(a.Get(),b.Get());
                });
            return false;
        }
        auto& primary=resources->primary;
        if(!primary.publish(frame.swap,frame.queue,stamp,true)){
            ++unavailable;tickets={};control.invalidate();return false;
        }
        if(!primary.acquire(stamp,lease,screen::Acquire::enqueue_gpu_wait)){
            primary.discard(stamp);++unavailable;tickets={};control.invalidate();return false;
        }
        captureMs=now;serial=stamp.present;
        return true;
    }catch(...){disable();return false;}
}
void ReferenceMeter::record(ID3D12GraphicsCommandList* list,unsigned slot,
                            const std::array<ID3D12Resource*,2>& eyes,ID3D12Resource* legacyGain) noexcept {
    if(!lease.texture()||fault)return;
    try{
        resources->estimator->record(list,slot,lease.texture(),eyes,legacyGain,lastFov,eyeFov,aspect,
                                      D3D12_RESOURCE_STATE_GENERIC_READ,true);
        resources->copy(list,slot);
        copied=true;
    }catch(...){disable();}
}
void ReferenceMeter::finish(unsigned slot,uint64_t fence) noexcept {
    if(!lease.texture())return;
    try{
        resources->primary.finish(lease);
        if(fence&&copied&&!fault){
            tickets[slot]={fence,captureMs,serial};++submitted;
        }
    }catch(...){disable();}
}
void ReferenceMeter::describe(std::ostream& out) const {
    if(!enabled)return;
    out<<" sdrMeter="<<(fault?"fault":retiring?"retiring":resources?"ready":building.valid()?"starting":"waiting")
       <<" requests="<<requested<<" invalidReference="<<ineligible<<" missedReference="<<unavailable
       <<" metered="<<submitted<<" validReadings="<<accepted<<" rejected="<<rejected
       <<" extraEV="<<control.stops();
}
} // namespace flvr::preview

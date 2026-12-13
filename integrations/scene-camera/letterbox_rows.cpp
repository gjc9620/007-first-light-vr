// SPDX-License-Identifier: GPL-3.0-or-later
#include "letterbox_rows.hpp"
#include "native_queue.hpp"
#include <dxgi1_6.h>
#include <algorithm>
#include <format>
#include <stdexcept>
#include <utility>

namespace flvr::letterbox {
namespace {
using Microsoft::WRL::ComPtr;
constexpr unsigned borderRows = 12;
constexpr std::array<unsigned,6> permille{25,80,106,115,127,150};
void check(HRESULT result, const char* what) {
    if (FAILED(result)) throw std::runtime_error(std::format("{}: 0x{:08X}", what, unsigned(result)));
}
template<class T> ComPtr<T> native(IUnknown* published) {
    constexpr GUID baseId{0xadec44e2,0x61f0,0x45c3,{0xad,0x9f,0x1b,0x37,0x37,0x92,0x84,0xff}};
    ComPtr<IUnknown> base;
    ComPtr<T> result;
    const HRESULT hr=published->QueryInterface(baseId,reinterpret_cast<void**>(base.GetAddressOf()));
    if(hr==E_NOINTERFACE) check(published->QueryInterface(IID_PPV_ARGS(&result)),"native interface");
    else {
        check(hr,"Streamline base");
        if(!base) throw std::runtime_error("missing Streamline base");
        check(base.As(&result),"base interface");
    }
    return result;
}
template<class T> ComPtr<ID3D12Device> device_of(T* object) {
    ComPtr<ID3D12Device> device;
    check(object->GetDevice(IID_PPV_ARGS(&device)),"surface device");
    return native<ID3D12Device>(device.Get());
}
ComPtr<IUnknown> identity(IUnknown* object) {
    ComPtr<IUnknown> id;
    check(object->QueryInterface(IID_PPV_ARGS(&id)),"COM identity");
    return id;
}
UINT row_pitch(unsigned width) {
    constexpr UINT align=D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;
    return (width*4+align-1)&~(align-1);
}
UINT row_stride(unsigned width) {
    constexpr UINT align=D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT;
    return (row_pitch(width)+align-1)&~(align-1);
}
struct Slot {
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Resource> buffer;
    UINT64 capacity{}, until{}, serial{}, ms{};
    bool aperture{};
    void prepare(ID3D12Device* device, UINT64 bytes, UINT nodeMask) {
        if(!allocator) {
            ComPtr<ID3D12CommandAllocator> nextAllocator;
            ComPtr<ID3D12GraphicsCommandList> nextList;
            check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&nextAllocator)),"row allocator");
            check(device->CreateCommandList(nodeMask,D3D12_COMMAND_LIST_TYPE_DIRECT,nextAllocator.Get(),nullptr,
                                            IID_PPV_ARGS(&nextList)),"row list");
            check(nextList->Close(),"close initial row list");
            allocator=std::move(nextAllocator);list=std::move(nextList);
        }
        if(capacity<bytes) {
            D3D12_HEAP_PROPERTIES heap{};
            heap.Type=D3D12_HEAP_TYPE_READBACK;
            heap.CreationNodeMask=heap.VisibleNodeMask=nodeMask?nodeMask:1;
            D3D12_RESOURCE_DESC desc{};
            desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;desc.Width=bytes;desc.Height=1;
            desc.MipLevels=desc.DepthOrArraySize=desc.SampleDesc.Count=1;
            desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
            ComPtr<ID3D12Resource> next;
            check(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_COPY_DEST,
                                                  nullptr,IID_PPV_ARGS(&next)),"row readback buffer");
            buffer=std::move(next);capacity=bytes;
        }
        check(allocator->Reset(),"reset row allocator");
        check(list->Reset(allocator.Get(),nullptr),"reset row list");
    }
};
struct Queue {
    ComPtr<ID3D12CommandQueue> direct;
    ComPtr<IUnknown> queueId,deviceId;
    ComPtr<ID3D12Device> device;
    ComPtr<ID3D12Fence> fence;
    UINT64 last{};
    bool unsealed{};
    std::array<Slot,3> slots{};
    explicit Queue(ComPtr<ID3D12CommandQueue> q):direct(std::move(q)),queueId(identity(direct.Get())),
        device(device_of(direct.Get())) {
        deviceId=identity(device.Get());
        check(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)),"row fence");
    }
    UINT64 completed() const {
        const auto value=fence->GetCompletedValue();
        if(value==UINT64_MAX) throw std::runtime_error("row capture device removed");
        return value;
    }
    void seal() {
        if(unsealed) {
            check(direct->Signal(fence.Get(),last),"row completion signal");
            unsealed=false;
        }
    }
};
}

struct Reader::Impl {
    std::unique_ptr<Queue> gpu;
    IDXGISwapChain3* swapId{}; // Identity only; never dereferenced between callbacks.
    UINT width{},height{};
    DXGI_FORMAT format{};
    UINT64 generation{},lastSerial{};
    void invalidate() {
        if(gpu) for(auto& s:gpu->slots) s.serial=0;
    }
};
Reader::Reader()=default;
Reader::~Reader() noexcept {
    if(!impl||!impl->gpu) return;
    auto& q=*impl->gpu;
    try {
        if(FAILED(q.device->GetDeviceRemovedReason())) return;
        q.seal();
        if(q.completed()<q.last) check(q.fence->SetEventOnCompletion(q.last,nullptr),"drain row copies");
    } catch(...) {
        // A live queue with unprovable completion can still use these private allocations.
        if(SUCCEEDED(q.device->GetDeviceRemovedReason())) (void)impl->gpu.release();
    }
}
bool Reader::submit(IDXGISwapChain3* swap,ID3D12CommandQueue* sdkQueue,UINT64 serial,UINT64 generation,UINT64 ms,bool sampleAperture) {
    if(!swap||!sdkQueue||!serial||!generation) return false;
    if(!impl) impl=std::make_unique<Impl>();
    auto& s=*impl;
    if(generation<s.generation||(generation==s.generation&&serial<=s.lastSerial)) return false;
    DXGI_SWAP_CHAIN_DESC1 d{};
    check(swap->GetDesc1(&d),"row swap description");
    auto queue=gpu::native_direct_queue(sdkQueue);
    const bool newQueue=s.gpu && identity(queue.Get()).Get()!=s.gpu->queueId.Get();
    if(generation!=s.generation || newQueue || swap!=s.swapId ||
       d.Width!=s.width || d.Height!=s.height || d.Format!=s.format) {
        s.invalidate();
        if(generation!=s.generation) s.lastSerial=0;
        s.generation=generation;s.swapId=swap;s.width=d.Width;s.height=d.Height;s.format=d.Format;
    }
    if(newQueue) {
        auto& old=*s.gpu;
        if(SUCCEEDED(old.device->GetDeviceRemovedReason())) {
            old.seal();
            if(old.completed()<old.last) return false;
        }
        s.gpu.reset();
    }
    if(!d.Width||!d.Height||d.Width>D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
       d.Height>D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION||d.SampleDesc.Count!=1 ||
       (d.Format!=DXGI_FORMAT_R8G8B8A8_UNORM&&d.Format!=DXGI_FORMAT_B8G8R8A8_UNORM) ||
       (d.Flags&(DXGI_SWAP_CHAIN_FLAG_DISPLAY_ONLY|DXGI_SWAP_CHAIN_FLAG_HW_PROTECTED|DXGI_SWAP_CHAIN_FLAG_RESTRICTED_CONTENT))) return false;
    if(!s.gpu) s.gpu=std::make_unique<Queue>(std::move(queue));
    auto& q=*s.gpu;
    q.seal();
    const auto completed=q.completed();
    auto it=std::find_if(q.slots.begin(),q.slots.end(),[&](const Slot& slot){return !slot.serial&&slot.until<=completed;});
    if(it==q.slots.end()) return false;
    auto& slot=*it;
    const UINT index=swap->GetCurrentBackBufferIndex();
    if(index>=d.BufferCount) return false;
    ComPtr<ID3D12Resource> published;
    check(swap->GetBuffer(index,IID_PPV_ARGS(&published)),"row backbuffer");
    auto back=native<ID3D12Resource>(published.Get());
    const auto bd=back->GetDesc();
    if(identity(device_of(swap).Get()).Get()!=q.deviceId.Get() ||
       identity(device_of(back.Get()).Get()).Get()!=q.deviceId.Get() ||
       bd.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D||bd.Width!=d.Width||bd.Height!=d.Height ||
       bd.MipLevels!=1||bd.DepthOrArraySize!=1||bd.SampleDesc.Count!=1||bd.Format!=d.Format ||
       swap->GetCurrentBackBufferIndex()!=index) return false;
    if(q.last>=UINT64_MAX-1) throw std::overflow_error("row fence timeline exhausted");
    const auto pitch=row_pitch(d.Width),stride=row_stride(d.Width);
    const auto rows=borderRows+(sampleAperture?apertureRows:0);
    slot.prepare(q.device.Get(),UINT64(rows)*stride,q.direct->GetDesc().NodeMask);
    auto* list=slot.list.Get();
    D3D12_RESOURCE_BARRIER bar{};
    bar.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    bar.Transition={back.Get(),0,D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_COPY_SOURCE};
    list->ResourceBarrier(1,&bar);
    D3D12_TEXTURE_COPY_LOCATION from{},to{};
    from.pResource=back.Get();from.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    to.pResource=slot.buffer.Get();to.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint={d.Format,d.Width,1,1,pitch};
    for(unsigned row=0;row<rows;++row) {
        UINT y{};
        if(row<borderRows){
            const auto upper=row<6?row:borderRows-1-row;
            const auto top=d.Height*permille[upper]/1000;
            y=row<6?top:d.Height-1-top;
        }else y=(2*(row-borderRows)+1)*d.Height/(2*apertureRows);
        const D3D12_BOX area{0,y,0,d.Width,y+1,1};
        to.PlacedFootprint.Offset=UINT64(row)*stride;
        list->CopyTextureRegion(&to,0,0,0,&from,&area);
    }
    std::swap(bar.Transition.StateBefore,bar.Transition.StateAfter);
    list->ResourceBarrier(1,&bar);
    check(list->Close(),"close row copy");
    ID3D12CommandList* commands[]{list};
    slot.until=++q.last;
    q.unsealed=true;
    q.direct->ExecuteCommandLists(1,commands);
    q.seal();
    slot.serial=serial;slot.ms=ms;slot.aperture=sampleAperture;s.lastSerial=serial;
    return true;
}
std::optional<Sample> Reader::poll(bool measureNight) {
    if(!impl||!impl->gpu) return {};
    auto& s=*impl;
    auto& q=*s.gpu;
    Slot* pick{};
    for(auto& slot:q.slots)
        if(slot.serial&&(!pick||slot.until<pick->until)) pick=&slot;
    if(!pick||pick->until>q.completed()) return {};
    const auto stride=row_stride(s.width);
    const auto rows=borderRows+(pick->aperture?apertureRows:0);
    D3D12_RANGE read{0,SIZE_T(rows)*stride},none{};
    void* memory{};
    check(pick->buffer->Map(0,&read,&memory),"map complete row copy");
    Sample result{pick->serial,s.generation,pick->ms,s.width,s.height};
    auto readRows=[&](auto& grid,unsigned first){
        for(unsigned r=0;r<grid.size();++r){
            const auto* row=static_cast<const BYTE*>(memory)+size_t(first+r)*stride;
            for(unsigned i=0;i<grid[r].size();++i){
                const auto* rgb=row+4*((2*i+1)*s.width/(2*grid[r].size()));
                grid[r][i]=std::max({rgb[0],rgb[1],rgb[2]});
            }
        }
    };
    readRows(result.brightness,0);
    if(pick->aperture){
        readRows(result.aperture.emplace(),borderRows);
        static_assert(apertureRows==36&&apertureColumns==64);
        if(measureNight)
            result.exposure=preview::night::primary(static_cast<const BYTE*>(memory)+size_t(borderRows)*stride,
                                                    stride,s.width,s.format==DXGI_FORMAT_B8G8R8A8_UNORM);
        const auto* upper=static_cast<const BYTE*>(memory)+size_t(borderRows+26)*stride;
        result.choices=choice_keycaps(upper,upper+stride,s.width,s.height);
        const auto* title=static_cast<const BYTE*>(memory)+size_t(borderRows+24)*stride;
        result.title=chapter_title(title,title+stride,s.width,s.height);
    }
    pick->buffer->Unmap(0,&none);
    pick->serial=0;
    return result;
}
}

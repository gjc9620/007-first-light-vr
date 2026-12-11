// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <d3d12.h>
#include <stdexcept>

namespace flvr::gpu {
inline bool sampleable_eye_layout(int layout) noexcept {
    return layout==D3D12_BARRIER_LAYOUT_SHADER_RESOURCE || layout==D3D12_BARRIER_LAYOUT_COPY_DEST;
}
// Record paired transitions around sampling on the producer's verified DIRECT queue.
// Every eligible input is one mip, plane and array slice. No discard or write is used.
inline void sample_owned_layouts(ID3D12GraphicsCommandList7* list,const std::array<ID3D12Resource*,2>& colors,
                                 const std::array<int,2>& layouts,bool beforeSample) {
    std::array<D3D12_TEXTURE_BARRIER,2> barriers{};
    UINT count{};
    for(unsigned eye=0;eye<2;++eye){
        if(!sampleable_eye_layout(layouts[eye]))throw std::invalid_argument("Unverified source layout");
        if(layouts[eye]==D3D12_BARRIER_LAYOUT_SHADER_RESOURCE)continue;
        if(!list)throw std::runtime_error("Source copy destination requires enhanced barriers");
        auto& b=barriers[count++];
        b.pResource=colors[eye];
        b.SyncBefore=beforeSample?D3D12_BARRIER_SYNC_ALL:D3D12_BARRIER_SYNC_PIXEL_SHADING;
        b.SyncAfter=beforeSample?D3D12_BARRIER_SYNC_PIXEL_SHADING:D3D12_BARRIER_SYNC_ALL;
        b.AccessBefore=beforeSample?D3D12_BARRIER_ACCESS_COPY_DEST:D3D12_BARRIER_ACCESS_SHADER_RESOURCE;
        b.AccessAfter=beforeSample?D3D12_BARRIER_ACCESS_SHADER_RESOURCE:D3D12_BARRIER_ACCESS_COPY_DEST;
        b.LayoutBefore=beforeSample?D3D12_BARRIER_LAYOUT_COPY_DEST:D3D12_BARRIER_LAYOUT_SHADER_RESOURCE;
        b.LayoutAfter=beforeSample?D3D12_BARRIER_LAYOUT_SHADER_RESOURCE:D3D12_BARRIER_LAYOUT_COPY_DEST;
        b.Subresources={0,1,0,1,0,1};
    }
    if(!count)return;
    D3D12_BARRIER_GROUP group{};group.Type=D3D12_BARRIER_TYPE_TEXTURE;
    group.NumBarriers=count;group.pTextureBarriers=barriers.data();
    list->Barrier(1,&group);
}
}

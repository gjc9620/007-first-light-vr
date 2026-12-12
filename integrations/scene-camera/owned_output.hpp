// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Glacier/ZRender.hpp>
#include <Windows.h>
#include <cstdint>

namespace flvr::retail {
struct OwnedOutput {
    ZRenderGraphNode* graph{};
    void* destination{};
    ZRenderTexture2D* color{};
    ID3D12Resource* resource{};
    SRenderTexture2DDesc desc{};
};

template<class T>
bool snapshot(const void* object, std::size_t offset, T& result) {
    if (!object) return false;
    SIZE_T bytes{};
    const auto* source = static_cast<const std::byte*>(object) + offset;
    return ReadProcessMemory(GetCurrentProcess(), source, &result, sizeof(result), &bytes) && bytes == sizeof(result);
}

// Retail SHA-256 is checked before enabling the plugin. These two fields belong
// to this build's destination renderer. Both pointers were matched against the D3D12 creation events and live SDK pool.
// All other fields use the SDK.
inline bool observe_owner(const ZEntityRef& entity, OwnedOutput& result) {
    if (!entity) return false;
    auto* spatial = entity.QueryInterface<ZRenderableEntity>();
    auto* globals = SDK()->Globals();
    if (!spatial || !globals->D3D12ObjectPools || !*globals->D3D12ObjectPools) return false;
    auto* node = spatial->m_pRenderGraphData;
    if (!node || node->m_nType!=ZRenderGraphNode::DESTINATION || node->m_pRenderableEntity!=spatial) return false;
    auto& pool=(*globals->D3D12ObjectPools)->RenderTexture2Ds;
    void* destination{};
    ZRenderTexture2D* color{};
    if (!snapshot(node,0x58,destination) || !snapshot(destination,0x28,color) || !color || !pool.Contains(color)) return false;
    const auto index=reinterpret_cast<std::uintptr_t>(color)-reinterpret_cast<std::uintptr_t>(pool.m_pStart);
    if (!pool.m_Pool.m_nObjectSize || index%pool.m_Pool.m_nObjectSize) return false;
    ID3D12Resource* resource{};
    SRenderTexture2DDesc desc{};
    if (!snapshot(color,offsetof(ZRenderTexture2D,m_pResource),resource) || !resource ||
        !snapshot(color,offsetof(ZRenderTexture2D,m_Description),desc)) return false;
    // Guard snapshots across the renderer replacing an output. This is strictly
    // an identity observation, with no COM calls or ownership acquired here.
    ZRenderTexture2D* current{};
    if (!snapshot(destination,0x28,current) || current!=color || spatial->m_pRenderGraphData!=node) return false;
    result={node,destination,color,resource,desc};
    return true;
}
struct ObservedLayout {
    ID3D12Resource* resource{};
    std::uint32_t trackingMode{};
    std::int32_t defaultLayout{};
    const std::int32_t* first{};
    const std::int32_t* last{};
};

// Native Retail's texture-state resolver reads the single subresource layout
// when present; otherwise it reads the default. Keep the owner identity
// alongside the read, since a checkpoint can replace both pooled wrappers.
inline bool observe_layout(const OwnedOutput& o, std::int32_t& layout) {
    ObservedLayout state{}, confirm{};
    if (o.desc.nArraySize!=1 || o.desc.nMipLevels!=1 || !snapshot(o.color,8,state) || state.resource!=o.resource) return false;
    if(state.first==state.last) layout=state.defaultLayout;
    else {
        const auto begin=reinterpret_cast<std::uintptr_t>(state.first);
        const auto end=reinterpret_cast<std::uintptr_t>(state.last);
        if(!begin || end<begin || end-begin!=sizeof(std::int32_t) || !snapshot(state.first,0,layout)) return false;
    }
    if(!snapshot(o.color,8,confirm)) return false;
    return confirm.resource==state.resource && confirm.defaultLayout==state.defaultLayout &&
        confirm.first==state.first && confirm.last==state.last;
}

struct SchedulerSelection {
    std::uint32_t sourceHandle{},dependencies{},firstDependency{},surfaceKind{};
    bool active{},forced{},hidden{};
};

// Pinned Retail's normal RenderViewports OFFSCREEN decision, sampled only
// after observe_owner tied this node to the current mod instance.
inline bool observe_selection(const OwnedOutput& o,SchedulerSelection& s) {
    // These fields share one graph node. Read exactly through its active byte;
    // the destination and first dependency each have a separate lifetime.
    constexpr std::size_t visibilityOffset=0x18, activeOffset=0x80;
    std::uint8_t node[activeOffset-visibilityOffset+1];
    if(!snapshot(o.graph,visibilityOffset,node))return false;
    const auto field=[&](std::size_t offset,auto& value){
        CopyMemory(&value,node+(offset-visibilityOffset),sizeof(value));
    };
    std::uint32_t flags{};
    const std::uint32_t* first{};
    const std::uint32_t* last{};
    field(0x38,s.sourceHandle);field(0x4c,s.dependencies);field(0x54,flags);
    field(0x68,first);field(0x70,last);
    if(!snapshot(o.destination,0x194,s.surfaceKind))return false;
    const auto b=reinterpret_cast<std::uintptr_t>(first),e=reinterpret_cast<std::uintptr_t>(last);
    if(s.dependencies>256 || e<b || e-b!=s.dependencies*sizeof(std::uint32_t))return false;
    if(s.dependencies && (!first||!snapshot(first,0,s.firstDependency)))return false;
    s.active=node[activeOffset-visibilityOffset]!=0;s.forced=(flags&0x800)!=0;s.hidden=(node[0]&2)!=0;return true;
}

}

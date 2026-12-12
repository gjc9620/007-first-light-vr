// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "reference_frame.hpp"
#include "screen_meter.hpp"
#include "exposure_control.hpp"
#include <future>
#include <memory>
#include <ostream>

namespace flvr::preview {
// Owned by a single GPU session. Present serializes all calls. Destruction is on
// the OpenVR worker after the eye queue drains, including asynchronous setup.
class ReferenceMeter {
    struct Resources;
    std::future<std::unique_ptr<Resources>> building;
    std::unique_ptr<Resources> resources;
    screen::Lease lease;
    ExposureControl control;
    struct Ticket {uint64_t fence{},ms{},serial{};};
    std::array<Ticket,3> tickets{};
    uint64_t generation{},camera{},optics{},lastEpoch{},captureMs{},serial{};
    uint64_t requested{},ineligible{},submitted{},accepted{},rejected{},unavailable{};
    float lastFov{},aspect{},eyeFov{},scale{1.f};
    bool enabled{},fault{},copied{},retiring{};
    void reset() noexcept;
    void disable() noexcept;
    void poll(uint64_t completed,uint64_t now);
public:
    ReferenceMeter();
    ~ReferenceMeter();
    ReferenceMeter(const ReferenceMeter&)=delete;
    // True requests enhanced pixel + compute visibility for this list.
    bool begin(ID3D12CommandQueue* eyeQueue,const ReferenceFrame& frame,screen::Stamp stamp,
               uint64_t profile,float vfov,bool compatible,uint64_t completed) noexcept;
    void record(ID3D12GraphicsCommandList* list,unsigned slot,const std::array<ID3D12Resource*,2>& eyes,
                ID3D12Resource* legacyGain) noexcept;
    // Use fence=0 when the list was discarded permanently or a queue signal failed.
    void finish(unsigned slot,uint64_t fence) noexcept;
    float multiplier() const noexcept {return scale;}
    void describe(std::ostream& out) const;
};
} // namespace flvr::preview

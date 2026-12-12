// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "blit.hpp"
#include "optics.hpp"
#include <memory>
#include <stop_token>
#include <string>
namespace flvr::oxr {
enum class Layer { none, projection, theatre };
struct Frame {
    bool begun{},render{},tracking{},focused{};
    preview::HeadsetOptics optics{};
    int64_t period{};
};
class Session {
    struct Impl;
    std::unique_ptr<Impl> p;
public:
    explicit Session(ID3D12CommandQueue*,std::stop_token stop={});
    void request_exit() noexcept;
    ~Session();
    std::string description() const;
    Frame begin();
    bool can_copy() const;
    bool eyes(ID3D12Resource*,ID3D12Resource*,const std::array<vr::VRTextureBounds_t,2>&,ProducerPoint producer={});
    bool screen(ID3D12Resource*);
    Layer end(Layer);
};
}

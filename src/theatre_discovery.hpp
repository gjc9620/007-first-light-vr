// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "transport.hpp"
#include <optional>

namespace flvr::theatre {
// A local, two-party rendezvous scoped to a process lifetime. The companion
// requests a fresh generation on every return from live stereo.
struct TheatreReceipt {
    uint64_t request{},version{},serial{};
};
class Discovery {
public:
    explicit Discovery(DWORD gamePid);
    ~Discovery();
    Discovery(const Discovery&)=delete;
    uint64_t request();
    void heartbeat(uint64_t request);
    void cancel(uint64_t request);
    uint64_t demand() const;
    void publish(uint64_t request,const Endpoint& endpoint,HWND window=nullptr);
    void withdraw();
    std::optional<Endpoint> find(uint64_t request) const;
    HWND source_window(uint64_t request) const;
    void shown(uint64_t request,uint64_t serial,std::wstring_view generation={});
    uint64_t last_shown(uint64_t request) const;
    TheatreReceipt receipt() const;
private:
    struct Data;
    std::unique_ptr<Data> data;
};
}

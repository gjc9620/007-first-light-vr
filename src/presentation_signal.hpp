#pragma once
#include <windows.h>
#include <string>

namespace flvr {
inline std::wstring presentation_event_name(DWORD gamePid) {
    return L"Local\\FirstLightVR_Stereo_" + std::to_wstring(gamePid);
}

// A late-starting or reloaded game plugin can publish the event at any time.
// The companion shows the theatre until the plugin signals an accepted pair.
class StereoSignal {
    std::wstring name;
    HANDLE event{};
    ULONGLONG retry{};
public:
    explicit StereoSignal(DWORD gamePid) : name(presentation_event_name(gamePid)) {}
    ~StereoSignal() { if (event) CloseHandle(event); }
    StereoSignal(const StereoSignal&) = delete;
    StereoSignal& operator=(const StereoSignal&) = delete;
    bool active() {
        const auto now = GetTickCount64();
        if (!event && now >= retry) {
            event = OpenEventW(SYNCHRONIZE,FALSE,name.c_str());
            retry = now + 500;
        }
        return event && WaitForSingleObject(event,0) == WAIT_OBJECT_0;
    }
};
}

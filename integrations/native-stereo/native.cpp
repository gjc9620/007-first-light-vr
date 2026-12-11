// SPDX-License-Identifier: GPL-3.0-or-later
#include <IPluginInterface.hpp>
#include <Windows.h>
#include "retail_compatibility.hpp"

namespace {
// Preserve the DLL identity used by older mod installations so an upgrade
// can replace the unsafe preview. This module registers no engine callbacks.
class NativeStereoCompatibility final : public zknt::IPluginInterface {
    void Init() override {
        if (!SDK()) return;
        wchar_t path[32768]{};
        const auto n = GetModuleFileNameW(nullptr,path,32768);
        const auto compatibility = n && n < 32768 ? flvr::inspect_retail(path) :
            flvr::NativeCompatibility::UnrecognizedBuild;
        const char* message = "Unverified executable. Use the theatre companion.";
        if (compatibility == flvr::NativeCompatibility::MissingRenderFormat)
            message = "Retail 1.4.0.0 lacks the required native multiview G-buffer "
                      "format combination (depth 20, colors 24/28/28/37). Use the theatre companion.";
        else if (compatibility == flvr::NativeCompatibility::RenderFormatListed)
            message = "The renderer lists the multiview format. Mission stereo is unverified. Use the theatre companion.";
        SDK()->Log(spdlog::level::info,std::string("[FirstLightNativeStereo] ") + message);
    }
};
}
DEFINE_ZKNT_PLUGIN(NativeStereoCompatibility)

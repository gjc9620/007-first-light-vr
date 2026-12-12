// SPDX-License-Identifier: GPL-3.0-or-later
#include "driver.hpp"
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <vector>
int wmain(int argc,wchar_t** argv) {
    try {
        if(argc==3&&std::wstring_view(argv[1])==L"--self-test"){ScratchDirectory scratch(argv[2]);self_test(scratch.path());return 0;}
        std::vector<std::filesystem::path> paths;bool hardware=false;
        for(int i=1;i<argc;++i){if(std::wstring_view(argv[i])==L"--hardware")hardware=true;else paths.emplace_back(argv[i]);}
        if(paths.size()!=3)throw std::runtime_error("usage: SurfaceReplay shader.hlsl input_directory result_directory [--hardware]");
        dispatch_surface(paths[0],paths[1],paths[2],hardware);return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

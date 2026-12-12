// SPDX-License-Identifier: GPL-3.0-or-later
#include "../integrations/scene-camera/theatre_host.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>
namespace fs=std::filesystem;
struct TempFile{
    fs::path path;
    ~TempFile(){std::error_code e;fs::remove(path,e);}
};
int wmain(int argc,wchar_t** argv)try{
    if(argc!=2||!flvr::theatre::trusted_host_file(argv[1]))throw std::runtime_error("Clean pinned SDK was not recognized");
    wchar_t dir[MAX_PATH]{},name[MAX_PATH]{};
    if(!GetTempPathW(MAX_PATH,dir)||!GetTempFileNameW(dir,L"FLT",0,name))throw std::runtime_error("temporary file");
    TempFile temp{name};
    fs::copy_file(argv[1],temp.path,fs::copy_options::overwrite_existing);
    const auto put=[&](std::streamoff offset,std::string_view bytes){
        std::fstream f(temp.path,std::ios::binary|std::ios::in|std::ios::out);f.exceptions(std::ios::badbit|std::ios::failbit);
        f.seekp(offset);f.write(bytes.data(),bytes.size());
    };
    constexpr char shadow[]="ZKntSdk.101.pdb";
    put(0x8f1b40,std::string_view(shadow,sizeof(shadow)));
    if(!flvr::theatre::trusted_host_file(temp.path.c_str()))throw std::runtime_error("Shadow image ABI check failed");
    put(0x2000,std::string_view("modified fixture",16));
    if(flvr::theatre::trusted_host_file(temp.path.c_str()))throw std::runtime_error("Changed SDK accepted");
    std::cout<<"PASS release SDK, CR-style changed PDB name and changed executable bytes.\n";
    return 0;
}catch(const std::exception& ex){std::cerr<<ex.what()<<"\n";return 1;}

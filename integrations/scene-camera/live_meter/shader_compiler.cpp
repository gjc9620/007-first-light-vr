// SPDX-License-Identifier: GPL-3.0-or-later
#include <d3d11shader.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include "meter_shader.inl"

namespace {
using Microsoft::WRL::ComPtr;
struct Entry {
    const char* name;
    std::array<UINT,3> group;
};
constexpr Entry entries[]={{"reset",{8,1,1}},{"thumbnail",{16,16,1}},{"score",{64,1,1}},
                          {"choose",{64,1,1}},{"measure",{64,1,1}},{"finish",{1,1,1}}};

ComPtr<ID3DBlob> compile(const Entry& entry) {
    ComPtr<ID3DBlob> code,errors;
    const auto hr=D3DCompile(meterShader,sizeof(meterShader)-1,"fixed exposure",nullptr,nullptr,entry.name,
                             "cs_5_0",D3DCOMPILE_ENABLE_STRICTNESS|D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
    if(FAILED(hr)){
        const auto detail=errors ? static_cast<const char*>(errors->GetBufferPointer()) : "No compiler diagnostics";
        throw std::runtime_error(std::string(entry.name)+": "+detail);
    }
    ComPtr<ID3D11ShaderReflection> reflection;
    if(FAILED(D3DReflect(code->GetBufferPointer(),code->GetBufferSize(),IID_PPV_ARGS(&reflection))))
        throw std::runtime_error(std::string("Could not reflect shader ")+entry.name);
    std::array<UINT,3> size{};
    reflection->GetThreadGroupSize(&size[0],&size[1],&size[2]);
    if(size!=entry.group)throw std::runtime_error(std::string("Compute dispatch shape mismatch for ")+entry.name);
    return code;
}

std::string generatedHeader() {
    std::ostringstream out;
    out<<"// Generated from the six measured CS 5.0 entry points.\nnamespace {\n";
    constexpr char hex[]="0123456789abcdef";
    for(const auto& entry:entries){
        const auto code=compile(entry);
        const auto* bytes=static_cast<const unsigned char*>(code->GetBufferPointer());
        out<<"alignas(4) constexpr unsigned char cs_"<<entry.name<<"[]={";
        for(size_t i=0;i<code->GetBufferSize();++i){
            if(i%24==0)out<<"\n";
            const auto byte=bytes[i];
            out<<"0x"<<hex[byte>>4]<<hex[byte&15]<<",";
        }
        out<<"\n};\n";
    }
    out<<"constexpr struct {const char* name; D3D12_SHADER_BYTECODE code;} fixedMeterPasses[]={\n";
    for(const auto& e:entries)out<<"{\""<<e.name<<"\",{cs_"<<e.name<<",sizeof(cs_"<<e.name<<")}},\n";
    out<<"};\n}\n";
    return out.str();
}
}
int wmain(int argc,wchar_t** argv) {
    try{
        const bool verify=argc==3 && std::wstring(argv[1])==L"--verify";
        if(!verify && argc!=2)throw std::invalid_argument("Expected [--verify] <generated header>");
        const std::filesystem::path file=argv[verify?2:1];
        auto generated=generatedHeader();
        if(verify){
            std::ifstream in(file,std::ios::binary);
            if(!in)throw std::runtime_error("Could not read embedded shaders");
            const std::string current{std::istreambuf_iterator<char>(in),{}};
            if(in.bad() || current!=generated)throw std::runtime_error("Embedded shader bytes differ from the current HLSL");
        }else{
            std::ofstream out(file,std::ios::binary|std::ios::trunc);
            out.write(generated.data(),static_cast<std::streamsize>(generated.size()));
            out.close();
            if(!out)throw std::runtime_error("Could not write embedded shaders");
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

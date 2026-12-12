cmake_minimum_required(VERSION 3.22)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(FirstLightEyeShaders LANGUAGES CXX)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    enable_testing()
endif()

add_executable(FLVREyeShaderCompiler shader_compiler.cpp compile.hpp sources.hpp)
target_compile_features(FLVREyeShaderCompiler PRIVATE cxx_std_17)
target_compile_definitions(FLVREyeShaderCompiler PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(FLVREyeShaderCompiler PRIVATE d3dcompiler)

set(generated_dir "${CMAKE_CURRENT_BINARY_DIR}/generated/$<CONFIG>")
set(bytecode_header "${generated_dir}/flvr_eye_bytecode.inl")
add_custom_command(OUTPUT "${bytecode_header}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${generated_dir}"
    COMMAND FLVREyeShaderCompiler "${bytecode_header}.tmp"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${bytecode_header}.tmp" "${bytecode_header}"
    COMMAND "${CMAKE_COMMAND}" -E rm -f "${bytecode_header}.tmp"
    DEPENDS FLVREyeShaderCompiler compile.hpp sources.hpp
    COMMENT "Compiling the eye conversion, content witness and exposure shaders"
    VERBATIM)
add_custom_target(FLVREyeShaders ALL DEPENDS "${bytecode_header}")
if(TARGET FirstLightSceneStereo)
    add_library(FLVREmbeddedEyeShaders INTERFACE)
    add_dependencies(FLVREmbeddedEyeShaders FLVREyeShaders)
    target_compile_definitions(FLVREmbeddedEyeShaders INTERFACE FLVR_PRECOMPILED_EYE_SHADERS)
    target_link_libraries(FirstLightSceneStereo PRIVATE FLVREmbeddedEyeShaders)
    target_include_directories(FLVREmbeddedEyeShaders INTERFACE "${generated_dir}")
endif()

add_test(NAME firstlight-embedded-eye-shaders
    COMMAND FLVREyeShaderCompiler --verify "${bytecode_header}")

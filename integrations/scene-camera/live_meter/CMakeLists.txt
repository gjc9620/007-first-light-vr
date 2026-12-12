cmake_minimum_required(VERSION 3.22)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(FirstLightFixedMeter LANGUAGES CXX)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    enable_testing()
endif()

# Compile the measured HLSL once per build configuration. Users receive only
# the enclosing plug-in DLL, without loose shader files or a build-time tool.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/meter.hlsl")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/meter.hlsl" METER_SHADER_SOURCE)
configure_file(meter_shader.inl.in meter_shader.inl @ONLY)
add_executable(FLVRMeterShaderCompiler shader_compiler.cpp)
target_compile_features(FLVRMeterShaderCompiler PRIVATE cxx_std_17)
target_compile_definitions(FLVRMeterShaderCompiler PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(FLVRMeterShaderCompiler PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(FLVRMeterShaderCompiler PRIVATE d3dcompiler)

set(meter_generated_dir "${CMAKE_CURRENT_BINARY_DIR}/generated/$<CONFIG>")
set(meter_bytecode "${meter_generated_dir}/meter_bytecode.inl")
add_custom_command(OUTPUT "${meter_bytecode}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${meter_generated_dir}"
    COMMAND FLVRMeterShaderCompiler "${meter_bytecode}.tmp"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${meter_bytecode}.tmp" "${meter_bytecode}"
    COMMAND "${CMAKE_COMMAND}" -E rm -f "${meter_bytecode}.tmp"
    DEPENDS FLVRMeterShaderCompiler "${CMAKE_CURRENT_SOURCE_DIR}/meter.hlsl" "${CMAKE_CURRENT_BINARY_DIR}/meter_shader.inl"
    COMMENT "Compiling six fixed-exposure compute shaders for the plug-in"
    VERBATIM)
add_library(FLVRFixedMeter STATIC meter.cpp meter.hpp "${meter_bytecode}")
target_compile_features(FLVRFixedMeter PUBLIC cxx_std_17)
target_compile_definitions(FLVRFixedMeter PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_include_directories(FLVRFixedMeter PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" PRIVATE "${meter_generated_dir}")
target_link_libraries(FLVRFixedMeter PUBLIC d3d12)
add_test(NAME fixed-meter-embedded-shaders
    COMMAND FLVRMeterShaderCompiler --verify "${meter_bytecode}")

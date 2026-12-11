cmake_minimum_required(VERSION 3.22)
project(FirstLightVR VERSION 0.1.0 LANGUAGES CXX)

if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR
   NOT CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
    message(FATAL_ERROR "FirstLightVR requires a Windows x64 MSVC toolchain. Configure with -A x64.")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# The OpenVR 2.5.1 release tag resolves to this commit. Cache verified files in
# the build tree so a previously configured checkout also builds offline.
set(openvr_commit ae46a8dd0172580648c8922658a100439115d3eb)
set(openvr_dir "${CMAKE_BINARY_DIR}/_deps/openvr-2.5.1")
function(fetch_openvr path digest)
    set(destination "${openvr_dir}/${path}")
    if(EXISTS "${destination}")
        file(SHA256 "${destination}" existing)
        if(existing STREQUAL digest)
            return()
        endif()
    endif()
    get_filename_component(parent "${destination}" DIRECTORY)
    file(MAKE_DIRECTORY "${parent}")
    file(DOWNLOAD
        "https://raw.githubusercontent.com/ValveSoftware/openvr/${openvr_commit}/${path}"
        "${destination}.part"
        EXPECTED_HASH "SHA256=${digest}" TLS_VERIFY ON TIMEOUT 90)
    file(RENAME "${destination}.part" "${destination}")
endfunction()
fetch_openvr(headers/openvr.h 94e5545370159c85f87cd6e15dd3739f7c919fc7a6e869f5e4ed463533a07ed0)
fetch_openvr(lib/win64/openvr_api.lib a0bf57c5920f569e8d21ab3e5bc95bac4b73e2016217f8b5b93495a2a7197bbb)
fetch_openvr(bin/win64/openvr_api.dll 54ad7fe4cdb4d88fa818dbf8eb3d1f8ca2ae3b34d2ff115f87191d7d88e0a009)
fetch_openvr(LICENSE f56ff606104d4ef18e617921a75c73ad73b5a1a1d70c69590c29de16919e04ad)

add_executable(FirstLightVR src/screen.cpp)
target_compile_features(FirstLightVR PRIVATE cxx_std_20)
target_compile_options(FirstLightVR PRIVATE /utf-8 /EHsc)
target_link_options(FirstLightVR PRIVATE /Brepro)
target_compile_definitions(FirstLightVR PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(FirstLightVR SYSTEM PRIVATE "${openvr_dir}/headers")
target_link_libraries(FirstLightVR PRIVATE
    "${openvr_dir}/lib/win64/openvr_api.lib" d3d11 dxgi windowsapp dwmapi user32 gdi32)
add_custom_command(TARGET FirstLightVR POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${openvr_dir}/bin/win64/openvr_api.dll"
        "$<TARGET_FILE_DIR:FirstLightVR>/openvr_api.dll" VERBATIM)

add_custom_command(TARGET FirstLightVR POST_BUILD
    COMMAND "${CMAKE_COMMAND}" "-DINPUT=$<TARGET_FILE:FirstLightVR>" "-DOUTPUT=$<TARGET_FILE_DIR:FirstLightVR>/FirstLightVR.sha256"
        -P "${CMAKE_SOURCE_DIR}/cmake/WriteSha256.cmake" VERBATIM)
install(FILES "$<TARGET_FILE_DIR:FirstLightVR>/FirstLightVR.sha256" DESTINATION bin)

include(cmake/Stereo.cmake)
option(FLVR_BUILD_ZKNT_PLUGINS "Build experimental integration modules for ZKntSDK" OFF)
if(FLVR_BUILD_ZKNT_PLUGINS)
    include(cmake/ZKntSDK.cmake)
    add_subdirectory(integrations/native-stereo)
    add_subdirectory(integrations/scene-camera)
endif()
add_executable(FirstLightVR-Sim tests/stereo_sim.cpp tests/scene_submit.cpp)
target_compile_features(FirstLightVR-Sim PRIVATE cxx_std_20)
target_compile_options(FirstLightVR-Sim PRIVATE /utf-8 /EHsc)
target_compile_definitions(FirstLightVR-Sim PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_options(FirstLightVR-Sim PRIVATE /Brepro)
target_link_libraries(FirstLightVR-Sim PRIVATE FirstLightVRStereo d3d12 dxgi d3dcompiler)
enable_testing()
add_test(NAME geometry-stereo-warp COMMAND FirstLightVR-Sim)
add_test(NAME scene-output-protocol COMMAND FirstLightVR-Sim --scene-submit)
add_test(NAME menu-stereo-signal COMMAND FirstLightVR-Sim --menu-switch)
add_test(NAME array-stereo-warp COMMAND FirstLightVR-Sim --array)
add_test(NAME array-stereo-enhanced COMMAND FirstLightVR-Sim --array-enhanced)
add_executable(FirstLightVR-CaptureTest tests/pair_capture.cpp)
target_link_libraries(FirstLightVR-CaptureTest PRIVATE FirstLightVRStereo)
add_test(NAME submitted-pair-png-warp COMMAND FirstLightVR-CaptureTest)

install(TARGETS FirstLightVR RUNTIME DESTINATION bin)
install(TARGETS FirstLightVR-Sim RUNTIME DESTINATION tools)
install(FILES "${openvr_dir}/bin/win64/openvr_api.dll" DESTINATION bin)
install(FILES "${openvr_dir}/LICENSE" DESTINATION licenses RENAME OpenVR-LICENSE.txt)
install(FILES README.md DESTINATION .)
install(FILES LICENSE DESTINATION licenses OPTIONAL)
install(DIRECTORY docs/ DESTINATION docs OPTIONAL)

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}-preview.5")
set(CPACK_PACKAGE_FILE_NAME "FirstLightVR-${CPACK_PACKAGE_VERSION}-win64")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
set(CPACK_PACKAGE_CHECKSUM SHA256)
include(CPack)

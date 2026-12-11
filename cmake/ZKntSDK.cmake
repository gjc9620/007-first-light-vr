# Pinned headers for the e4af600 ZKntSDK plugin ABI. Do not build or install
# the SDK host or any of its example mods as a side effect of building this mod.
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
function(flvr_header_source name repo revision)
    FetchContent_Declare(${name} URL "https://codeload.github.com/${repo}/zip/${revision}"
        SOURCE_SUBDIR "flvr-headers-only")
    FetchContent_MakeAvailable(${name})
    set(${name}_SOURCE_DIR "${${name}_SOURCE_DIR}" PARENT_SCOPE)
endfunction()
flvr_header_source(zknt OrfeasZ/ZKntSDK e4af60005b340b6b36c6fc3d532766b5396de7f8)
flvr_header_source(cr fungos/cr 1c3f8302320dee8206cf85d6aeb9e9a9cd78b527)
flvr_header_source(imgui ocornut/imgui 8936b58fe26e8c3da834b8f60b06511d537b4c63)
flvr_header_source(implot epezent/implot 524f9fcd48d76c13fdf94c5ffbba8787a1ff7e39)
flvr_header_source(spdlog gabime/spdlog 79524ddd08a4ec981b7fea76afd08ee05f83755d)
flvr_header_source(dxheaders microsoft/DirectX-Headers ee479f0bd5f7b884f202bcf0c3f076cc050dd256)

add_library(flvr_plugin_imgui STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp" "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp" "${imgui_SOURCE_DIR}/imgui_widgets.cpp")
target_include_directories(flvr_plugin_imgui PUBLIC "${imgui_SOURCE_DIR}")
add_library(flvr_zknt_sdk INTERFACE)
target_compile_features(flvr_zknt_sdk INTERFACE cxx_std_23)
target_compile_definitions(flvr_zknt_sdk INTERFACE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(flvr_zknt_sdk INTERFACE /bigobj /utf-8 /EHsc)
target_link_libraries(flvr_zknt_sdk INTERFACE flvr_plugin_imgui)
target_include_directories(flvr_zknt_sdk SYSTEM INTERFACE
    "${zknt_SOURCE_DIR}/ZKntSdk/Include" "${cr_SOURCE_DIR}/cr" "${implot_SOURCE_DIR}"
    "${spdlog_SOURCE_DIR}/include" "${dxheaders_SOURCE_DIR}/include")

add_library(FirstLightCameraProbe SHARED "${CMAKE_CURRENT_LIST_DIR}/../integrations/zknt/camera_probe.cpp")
target_link_libraries(FirstLightCameraProbe PRIVATE flvr_zknt_sdk)
target_link_options(FirstLightCameraProbe PRIVATE /Brepro)

install(FILES "${zknt_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME ZKntSDK.txt)
install(FILES "${cr_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME cr.txt)
install(FILES "${imgui_SOURCE_DIR}/LICENSE.txt" DESTINATION licenses RENAME imgui.txt)
install(FILES "${implot_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME implot.txt)
install(FILES "${spdlog_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME spdlog.txt)
install(FILES "${spdlog_SOURCE_DIR}/include/spdlog/fmt/bundled/fmt.license.rst" DESTINATION licenses RENAME fmt.txt)
install(FILES "${dxheaders_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME DirectX-Headers.txt)

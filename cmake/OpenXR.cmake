# SPDX-License-Identifier: GPL-3.0-or-later
# Khronos OpenXR-SDK release-1.1.63. The SDK includes generated sources.
# Link flvr_openxr_loader, or call flvr_deploy_openxr(target). The Windows
# loader is static; the user's registered OpenXR runtime is selected by it.
include_guard(GLOBAL)

set(FLVR_OPENXR_ARCHIVE "" CACHE FILEPATH
    "Optional offline Khronos OpenXR-SDK archive (the pinned commit and SHA256 are required)")

function(flvr_prepare_openxr)
    set(commit f2448a8797c85814aa892efc1ab8707900fbcc78)
    set(sha256 1681e0f6c9633c73117c2fc376d1fe71cbd6fdd2aeb896ed5854ff022aa82eaa)
    set(cache_dir "${CMAKE_BINARY_DIR}/_deps/openxr")
    file(MAKE_DIRECTORY "${cache_dir}")
    if(FLVR_OPENXR_ARCHIVE)
        get_filename_component(archive "${FLVR_OPENXR_ARCHIVE}" ABSOLUTE BASE_DIR "${CMAKE_SOURCE_DIR}")
    else()
        set(archive "${cache_dir}/OpenXR-SDK-1.1.63.tar.gz")
        if(NOT EXISTS "${archive}")
            file(DOWNLOAD "https://codeload.github.com/KhronosGroup/OpenXR-SDK/tar.gz/${commit}"
                "${archive}.part" EXPECTED_HASH "SHA256=${sha256}" TLS_VERIFY ON TIMEOUT 90)
            file(RENAME "${archive}.part" "${archive}")
        endif()
    endif()
    if(NOT EXISTS "${archive}")
        message(FATAL_ERROR "OpenXR SDK archive does not exist: ${archive}")
    endif()
    file(SHA256 "${archive}" actual)
    if(NOT actual STREQUAL sha256)
        message(FATAL_ERROR "Invalid SHA256 for OpenXR SDK archive: ${archive} (expected ${sha256}, found ${actual})")
    endif()

    # Re-extract from the verified archive on configure. This also restores
    # any missing generated source without requiring Python or network access.
    file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${cache_dir}")
    set(sdk "${cache_dir}/OpenXR-SDK-${commit}")

    # Scope these to Khronos. Only use SDK-bundled JsonCpp and the Windows
    # graphics headers. Optional system SDKs must not influence the binary.
    set(DYNAMIC_LOADER OFF)
    set(BUILD_LOADER ON)
    set(BUILD_WITH_SYSTEM_JSONCPP OFF)
    set(BUILD_FORCE_GENERATION OFF)
    set(BUILD_TESTING OFF)
    set(CMAKE_DISABLE_FIND_PACKAGE_JsonCpp ON)
    set(CMAKE_DISABLE_FIND_PACKAGE_Python3 ON)
    set(CMAKE_DISABLE_FIND_PACKAGE_OpenGL ON)
    set(CMAKE_DISABLE_FIND_PACKAGE_Vulkan ON)
    add_subdirectory("${sdk}" "${cache_dir}/build" EXCLUDE_FROM_ALL)
    set_target_properties(openxr_loader PROPERTIES
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    # The loader does not use RTTI. MSVC otherwise hashes the absolute source
    # path into three internal log-recorder type names in a shipping binary.
    target_compile_options(openxr_loader PRIVATE "$<$<COMPILE_LANGUAGE:C,CXX>:/Brepro>"
        "$<$<COMPILE_LANGUAGE:CXX>:/GR->")
    add_library(flvr_openxr_loader ALIAS openxr_loader)

    install(FILES "${sdk}/LICENSE" DESTINATION licenses RENAME OpenXR-Apache-2.0.txt)
    install(FILES "${sdk}/src/external/jsoncpp/LICENSE" DESTINATION licenses RENAME OpenXR-JsonCpp.txt)
endfunction()

flvr_prepare_openxr()

function(flvr_deploy_openxr target)
    target_link_libraries(${target} PRIVATE flvr_openxr_loader)
endfunction()

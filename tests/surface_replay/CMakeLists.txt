cmake_minimum_required(VERSION 3.22)
project(FirstLightSurfaceReplay LANGUAGES CXX)

if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Use an x64 MSVC build with the Windows SDK")
endif()

add_library(SurfaceGpuDriver STATIC driver.cpp)
target_compile_features(SurfaceGpuDriver PUBLIC cxx_std_20)
target_compile_definitions(SurfaceGpuDriver PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(SurfaceGpuDriver PUBLIC d3d12 dxgi d3dcompiler)
add_executable(SurfaceReplay main.cpp fixture.cpp)
target_link_libraries(SurfaceReplay PRIVATE SurfaceGpuDriver)
add_executable(SurfaceRestoreRegression restore_fixture.cpp)
target_link_libraries(SurfaceRestoreRegression PRIVATE SurfaceGpuDriver)

enable_testing()
add_test(NAME software-surface-rows COMMAND SurfaceReplay --self-test "${CMAKE_CURRENT_BINARY_DIR}/fixture")
add_test(NAME actual-restore-software COMMAND SurfaceRestoreRegression
    "${CMAKE_CURRENT_SOURCE_DIR}/restore.hlsl" "${CMAKE_CURRENT_BINARY_DIR}/restore-results")
set_tests_properties(software-surface-rows actual-restore-software PROPERTIES TIMEOUT 120)

find_package(Python3 3.10 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME replay-scene-agreement
        COMMAND "${Python3_EXECUTABLE}" -B -m unittest -v test_validate_agreement
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME shared-reference-software
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test_shared_reference.py" "$<TARGET_FILE:SurfaceReplay>")
    set_tests_properties(shared-reference-software PROPERTIES TIMEOUT 120)
endif()

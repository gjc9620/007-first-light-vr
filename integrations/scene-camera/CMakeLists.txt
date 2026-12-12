add_library(FirstLightSceneStereo SHARED
    scene_camera.cpp owned_output.hpp
    live_preview.cpp linear_eye.cpp stereo_exposure.cpp source_witness.cpp capture.cpp
    ../native-stereo/retail_compatibility.cpp)
target_link_libraries(FirstLightSceneStereo PRIVATE FirstLightTheatreTransport advapi32)
target_link_libraries(FirstLightSceneStereo PRIVATE flvr_zknt_sdk crypt32 d3d12 dxgi d3dcompiler "${openvr_dir}/lib/win64/openvr_api.lib")
target_include_directories(FirstLightSceneStereo PRIVATE "${CMAKE_SOURCE_DIR}/src" "${CMAKE_CURRENT_SOURCE_DIR}/../native-stereo" "${openvr_dir}/headers")
target_compile_definitions(FirstLightSceneStereo PRIVATE FLVR_STEREO_EXPOSURE FLVR_HEADSET_PROJECTION)
target_link_options(FirstLightSceneStereo PRIVATE /Brepro)
add_custom_command(TARGET FirstLightSceneStereo POST_BUILD
    COMMAND "${CMAKE_COMMAND}" "-DINPUT=$<TARGET_FILE:FirstLightSceneStereo>" "-DOUTPUT=$<TARGET_FILE_DIR:FirstLightSceneStereo>/FirstLightSceneStereo.sha256"
    -P "${CMAKE_SOURCE_DIR}/cmake/WriteSha256.cmake" VERBATIM)
install(TARGETS FirstLightSceneStereo RUNTIME DESTINATION plugins)
install(FILES "$<TARGET_FILE_DIR:FirstLightSceneStereo>/FirstLightSceneStereo.sha256" DESTINATION plugins)
install(FILES "${CMAKE_SOURCE_DIR}/assets/scene-camera/chunk0patch1.rpkg" DESTINATION assets/scene-camera)
install(FILES "${CMAKE_SOURCE_DIR}/scripts/manage-camera.ps1" DESTINATION scripts)
enable_testing()
add_executable(FirstLightVR-ProjectionTest "${CMAKE_SOURCE_DIR}/tests/headset_projection.cpp")
target_compile_features(FirstLightVR-ProjectionTest PRIVATE cxx_std_20)
target_include_directories(FirstLightVR-ProjectionTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${openvr_dir}/headers")
add_test(NAME headset-optical-rays COMMAND FirstLightVR-ProjectionTest)
add_test(NAME camera-installer-roundtrip COMMAND powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File
    "${CMAKE_SOURCE_DIR}/tests/camera_installer.ps1" -SourceDirectory "${CMAKE_SOURCE_DIR}"
    -Plugin "$<TARGET_FILE:FirstLightSceneStereo>" -Companion "$<TARGET_FILE:FirstLightVR>" -OpenVR "${openvr_dir}/bin/win64/openvr_api.dll")
add_executable(FirstLightVR-DensityTest "${CMAKE_SOURCE_DIR}/tests/eye_density.cpp")
target_compile_features(FirstLightVR-DensityTest PRIVATE cxx_std_20)
target_include_directories(FirstLightVR-DensityTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${openvr_dir}/headers")
add_test(NAME recommended-eye-density COMMAND FirstLightVR-DensityTest)
add_executable(FirstLightVR-DensityColorTest "${CMAKE_SOURCE_DIR}/tests/density_color.cpp" linear_eye.cpp stereo_exposure.cpp)
target_compile_features(FirstLightVR-DensityColorTest PRIVATE cxx_std_20)
target_compile_definitions(FirstLightVR-DensityColorTest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_include_directories(FirstLightVR-DensityColorTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(FirstLightVR-DensityColorTest PRIVATE d3d12 dxgi d3dcompiler)
add_test(NAME recommended-density-shared-exposure COMMAND FirstLightVR-DensityColorTest)
add_executable(FirstLightVR-ContentTest "${CMAKE_SOURCE_DIR}/tests/stereo_content.cpp")
target_compile_features(FirstLightVR-ContentTest PRIVATE cxx_std_20)
target_include_directories(FirstLightVR-ContentTest PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
add_test(NAME stereo-content-theatre-recovery COMMAND FirstLightVR-ContentTest)

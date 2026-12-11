add_library(FirstLightNativeStereo SHARED native.cpp)
target_compile_features(FirstLightNativeStereo PRIVATE cxx_std_23)
target_compile_definitions(FirstLightNativeStereo PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(FirstLightNativeStereo PRIVATE /EHsc /utf-8)
target_link_options(FirstLightNativeStereo PRIVATE /Brepro)
target_link_libraries(FirstLightNativeStereo PRIVATE flvr_zknt_sdk FirstLightVRStereo
    "${openvr_dir}/lib/win64/openvr_api.lib" crypt32 user32)
install(TARGETS FirstLightNativeStereo RUNTIME DESTINATION integrations/zknt/mods)

add_executable(FirstLightVR-SceneTest scene_activity_test.cpp)
target_compile_features(FirstLightVR-SceneTest PRIVATE cxx_std_17)
enable_testing()
add_test(NAME native-menu-events COMMAND FirstLightVR-SceneTest)

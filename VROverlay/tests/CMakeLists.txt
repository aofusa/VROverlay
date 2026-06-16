set(TEST_SOURCES
    test_main.cpp
    test_ring_buffer.cpp
    test_config.cpp
    test_default_config.cpp
    test_embedded_shaders.cpp
    test_transparency_processor.cpp
    test_clock_battery.cpp
    test_simd_formatter.cpp
    test_thread_affinity.cpp
    test_cpu_features.cpp
    test_overlay_attach.cpp
    test_transform_math.cpp
    test_overlay_pointer_draw.cpp
    test_overlay_pointer_stamp.cpp
    ../UI/OverlayPointerDraw.cpp
    ../UI/OverlayPointerStamp.cpp
    test_overlay_controller.cpp
    test_overlay_placement.cpp
    test_overlay_input.cpp
    test_wrist_hud_layout.cpp
    test_wrist_hud_font.cpp
    test_hud_pointer_interaction.cpp
    ../Config/ConfigManager.cpp
    ../Config/OverlayAttach.cpp
    ../OpenVRBridge/OverlayController.cpp
    ../OpenVRBridge/HandAttachTransform.cpp
    ../OpenVRBridge/OverlayPlacement.cpp
    ../OpenVRBridge/OverlayInputHandler.cpp
    ../OpenVRBridge/ControllerHandTelemetry.cpp
    ../UI/WristHudLayout.cpp
    ../UI/HudPointerInteraction.cpp
    ../GPU/WristHudFont.cpp
    ../GPU/ShaderCompiler.cpp
    ../GPU/EmbeddedShaders.cpp
    ../GPU/D3D12Device.cpp
    ../GPU/TransparencyProcessor.cpp
    ../SystemMonitor/BatteryPoller.cpp
    ../SystemMonitor/ClockReader.cpp
    ../include/ThreadAffinity.cpp
    ../include/CpuFeatures.cpp
    ../include/SimdDispatch.cpp
    ../include/ConsoleLog.cpp
    ../SystemMonitor/SIMDFormatter.asm
    ../SystemMonitor/SIMDFormatter_avx512.cpp
    ${d3d12memoryallocator_SOURCE_DIR}/src/D3D12MemAlloc.cpp
)

add_executable(VROverlayTests ${TEST_SOURCES})
add_dependencies(VROverlayTests embedded_shader_sources)

set_target_properties(VROverlayTests PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded"
)

set_source_files_properties(${EMBEDDED_SHADER_SOURCES} PROPERTIES GENERATED TRUE)

target_include_directories(VROverlayTests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/..
    ${CMAKE_CURRENT_SOURCE_DIR}/../include
    ${openvr_SOURCE_DIR}/headers
    ${d3d12memoryallocator_SOURCE_DIR}/include
    ${CMAKE_BINARY_DIR}
)

target_compile_options(VROverlayTests PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:/O2>"
    "$<$<COMPILE_LANGUAGE:CXX>:/arch:AVX2>"
    "$<$<COMPILE_LANGUAGE:CXX>:/EHsc>"
    "$<$<COMPILE_LANGUAGE:CXX>:/W4>"
    "$<$<COMPILE_LANGUAGE:CXX>:/permissive->"
    "$<$<COMPILE_LANGUAGE:CXX>:/DNDEBUG>"
    "$<$<COMPILE_LANGUAGE:CXX>:/DWIN32_LEAN_AND_MEAN>"
    "$<$<COMPILE_LANGUAGE:CXX>:/DUNICODE>"
    "$<$<COMPILE_LANGUAGE:CXX>:/D_UNICODE>"
)

set_source_files_properties(../SystemMonitor/SIMDFormatter_avx512.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<COMPILE_LANGUAGE:CXX>:/arch:AVX512>"
)
set_source_files_properties(../include/SimdDispatch.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<COMPILE_LANGUAGE:CXX>:/arch:AVX>"
)

string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")

target_link_libraries(VROverlayTests PRIVATE d3d12 dxgi dxguid d3dcompiler ntdll shell32 openvr_api64)
target_compile_definitions(VROverlayTests PRIVATE OPENVR_BUILD_STATIC)
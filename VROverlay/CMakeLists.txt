cmake_minimum_required(VERSION 3.29)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
project(VROverlay CXX ASM_NASM)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

if(NOT MSVC)
    message(FATAL_ERROR "VROverlay requires MSVC 2022+")
endif()

set(DXC_EXE "C:/Program Files (x86)/Windows Kits/10/bin/10.0.26100.0/x64/dxc.exe" CACHE FILEPATH "DXC compiler")
set(NASM_EXE "C:/Program Files/NASM/nasm.exe" CACHE FILEPATH "NASM assembler")

include(FetchContent)
FetchContent_Declare(
    openvr
    GIT_REPOSITORY https://github.com/ValveSoftware/openvr.git
    GIT_TAG v2.5.1
    GIT_SHALLOW TRUE
)
FetchContent_Declare(
    D3D12MemoryAllocator
    GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/D3D12MemoryAllocator.git
    GIT_TAG master
    GIT_SHALLOW TRUE
)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(openvr D3D12MemoryAllocator)

set(CMAKE_ASM_NASM_COMPILER ${NASM_EXE})
set(CMAKE_ASM_NASM_FLAGS "-f win64 -DWIN64")
enable_language(ASM_NASM)

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedBinary.cmake)

function(compile_hlsl SHADER_FILE TYPE ENTRY)
    get_filename_component(SHADER_NAME ${SHADER_FILE} NAME_WE)
    set(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/shaders/${SHADER_NAME}.cso")
    add_custom_command(
        OUTPUT ${OUTPUT}
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/shaders"
        COMMAND ${DXC_EXE} -T ${TYPE} -E ${ENTRY}
                -Fo ${OUTPUT}
                -I "${CMAKE_CURRENT_SOURCE_DIR}/GPU"
                ${CMAKE_CURRENT_SOURCE_DIR}/GPU/${SHADER_FILE}
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/GPU/${SHADER_FILE}
        COMMENT "Compiling ${SHADER_FILE}"
    )
    set(SHADER_CSOS ${SHADER_CSOS} ${OUTPUT} PARENT_SCOPE)
endfunction()

set(SHADER_CSOS "")
compile_hlsl(TransparencyCS.hlsl cs_6_6 CSMain)
compile_hlsl(OverlayPS.hlsl ps_6_6 PSMain)
compile_hlsl(WristHUD.mesh.hlsl ms_6_6 MeshMain)

set(EMBEDDED_SHADER_SOURCES
    ${CMAKE_CURRENT_BINARY_DIR}/transparency_cs_gen.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/overlay_ps_gen.cpp
    ${CMAKE_CURRENT_BINARY_DIR}/wrist_hud_ms_gen.cpp
)

add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/transparency_cs_gen.cpp
    COMMAND ${CMAKE_COMMAND}
        -DINPUT=${CMAKE_CURRENT_BINARY_DIR}/shaders/TransparencyCS.cso
        -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/transparency_cs_gen.cpp
        -DSYMBOL=transparency_cs
        -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedBinaryScript.cmake
    DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/shaders/TransparencyCS.cso
    COMMENT "Embedding TransparencyCS.cso"
)

add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/overlay_ps_gen.cpp
    COMMAND ${CMAKE_COMMAND}
        -DINPUT=${CMAKE_CURRENT_BINARY_DIR}/shaders/OverlayPS.cso
        -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/overlay_ps_gen.cpp
        -DSYMBOL=overlay_ps
        -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedBinaryScript.cmake
    DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/shaders/OverlayPS.cso
    COMMENT "Embedding OverlayPS.cso"
)

add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/wrist_hud_ms_gen.cpp
    COMMAND ${CMAKE_COMMAND}
        -DINPUT=${CMAKE_CURRENT_BINARY_DIR}/shaders/WristHUD.cso
        -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/wrist_hud_ms_gen.cpp
        -DSYMBOL=wrist_hud_ms
        -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedBinaryScript.cmake
    DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/shaders/WristHUD.cso
    COMMENT "Embedding WristHUD.cso"
)

set(SOURCES
    StartupGate.cpp
    main.cpp
    CaptureEngine/DXGICapture.cpp
    CaptureEngine/MonitorInfo.cpp
    CaptureEngine/WGCCapture.cpp
    CaptureEngine/CaptureRouter.cpp
    GPU/D3D11SharedBridge.cpp
    GPU/D3D12Device.cpp
    GPU/ResourcePool.cpp
    GPU/ShaderCompiler.cpp
    GPU/TransparencyProcessor.cpp
    GPU/WristHUDRenderer.cpp
    GPU/WristHudFont.cpp
    GPU/EmbeddedShaders.cpp
    OpenVRBridge/VROverlayManager.cpp
    OpenVRBridge/OverlayController.cpp
    OpenVRBridge/HandAttachTransform.cpp
    OpenVRBridge/OverlayPlacement.cpp
    OpenVRBridge/OverlayInputHandler.cpp
    OpenVRBridge/ControllerHandTelemetry.cpp
    SystemMonitor/BatteryPoller.cpp
    SystemMonitor/ClockReader.cpp
    Config/ConfigManager.cpp
    Config/OverlayAttach.cpp
    UI/SystemTray.cpp
    UI/WristHudLayout.cpp
    UI/OverlayPointerDraw.cpp
    UI/OverlayPointerStamp.cpp
    UI/HudPointerInteraction.cpp
    Input/DesktopMouseControl.cpp
    include/ThreadAffinity.cpp
    include/ConsoleLog.cpp
    include/CpuFeatures.cpp
    include/SimdDispatch.cpp
    SystemMonitor/SIMDFormatter_avx512.cpp
    ${d3d12memoryallocator_SOURCE_DIR}/src/D3D12MemAlloc.cpp
)

set(ASM_SOURCES SystemMonitor/SIMDFormatter.asm)

add_executable(VROverlay WIN32 ${SOURCES} ${ASM_SOURCES})

add_custom_target(embedded_shader_sources DEPENDS ${EMBEDDED_SHADER_SOURCES})
add_dependencies(VROverlay embedded_shader_sources)
set_source_files_properties(${EMBEDDED_SHADER_SOURCES} PROPERTIES GENERATED TRUE)

set(VROVERLAY_GATE_SOURCES
    StartupGate.cpp
    include/ConsoleLog.cpp
    include/CpuFeatures.cpp
    include/SimdDispatch.cpp
)
set_source_files_properties(${VROVERLAY_GATE_SOURCES} PROPERTIES
    COMPILE_OPTIONS "$<$<COMPILE_LANGUAGE:CXX>:/arch:AVX>"
)

set(VROVERLAY_AVX512_SOURCES SystemMonitor/SIMDFormatter_avx512.cpp)
set_source_files_properties(${VROVERLAY_AVX512_SOURCES} PROPERTIES
    COMPILE_OPTIONS "$<$<COMPILE_LANGUAGE:CXX>:/arch:AVX512>"
)

target_include_directories(VROverlay PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${openvr_SOURCE_DIR}/headers
    ${d3d12memoryallocator_SOURCE_DIR}/include
    ${CMAKE_CURRENT_BINARY_DIR}
)

target_compile_options(VROverlay PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:/O2>"
    "$<$<COMPILE_LANGUAGE:CXX>:/GL>"
    "$<$<COMPILE_LANGUAGE:CXX>:/arch:AVX2>"
    "$<$<COMPILE_LANGUAGE:CXX>:/fp:fast>"
    "$<$<COMPILE_LANGUAGE:CXX>:/GR->"
    "$<$<COMPILE_LANGUAGE:CXX>:/EHsc>"
    "$<$<COMPILE_LANGUAGE:CXX>:/W4>"
    "$<$<COMPILE_LANGUAGE:CXX>:/permissive->"
    "$<$<COMPILE_LANGUAGE:CXX>:/await>"
    "$<$<COMPILE_LANGUAGE:CXX>:/DWIN32_LEAN_AND_MEAN>"
    "$<$<COMPILE_LANGUAGE:CXX>:/DUNICODE>"
    "$<$<COMPILE_LANGUAGE:CXX>:/D_UNICODE>"
    "$<$<COMPILE_LANGUAGE:CXX>:/DNTDDI_VERSION=NTDDI_WIN11_GE>"
    "$<$<COMPILE_LANGUAGE:CXX>:/D_WIN32_WINNT=0x0A00>"
    "$<$<COMPILE_LANGUAGE:CXX>:/DOPENVR_BUILD_STATIC>"
)

target_link_options(VROverlay PRIVATE
    /LTCG /OPT:REF,ICF /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup
)

target_link_libraries(VROverlay PRIVATE
    d3d12 dxgi dxguid d3d11 d3dcompiler
    openvr_api64
    windowsapp
    runtimeobject
    ntdll
    dwmapi
    shlwapi
    user32 gdi32 shell32 ole32 oleaut32 comctl32
)

add_custom_command(
    TARGET VROverlay POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/openvr
        $<TARGET_FILE_DIR:VROverlay>/openvr
    COMMENT "Copy OpenVR action manifest next to VROverlay.exe"
)

add_subdirectory(tests)
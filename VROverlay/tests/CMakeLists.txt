set(TEST_SOURCES
    test_main.cpp
    test_ring_buffer.cpp
    test_config.cpp
    test_clock_battery.cpp
    test_simd_formatter.cpp
    test_thread_affinity.cpp
    ../Config/ConfigManager.cpp
    ../SystemMonitor/BatteryPoller.cpp
    ../SystemMonitor/ClockReader.cpp
    ../include/ThreadAffinity.cpp
    ../SystemMonitor/SIMDFormatter.asm
)

add_executable(VROverlayTests ${TEST_SOURCES})

set_target_properties(VROverlayTests PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded"
)

target_include_directories(VROverlayTests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/..
    ${CMAKE_CURRENT_SOURCE_DIR}/../include
)

target_compile_options(VROverlayTests PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:/O2>"
    "$<$<COMPILE_LANGUAGE:CXX>:/arch:AVX512>"
    "$<$<COMPILE_LANGUAGE:CXX>:/EHsc>"
    "$<$<COMPILE_LANGUAGE:CXX>:/W4>"
    "$<$<COMPILE_LANGUAGE:CXX>:/permissive->"
    "$<$<COMPILE_LANGUAGE:CXX>:/DNDEBUG>"
    "$<$<COMPILE_LANGUAGE:CXX>:/DWIN32_LEAN_AND_MEAN>"
    "$<$<COMPILE_LANGUAGE:CXX>:/DUNICODE>"
    "$<$<COMPILE_LANGUAGE:CXX>:/D_UNICODE>"
)

string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")

target_link_libraries(VROverlayTests PRIVATE ntdll)
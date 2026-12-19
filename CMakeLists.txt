cmake_minimum_required(VERSION 3.20)
project(TitleBar VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(TITLEBAR_BUILD_PS5 "Build TitleBar for the PS5 using the Payload SDK" OFF)
option(TITLEBAR_STRIP "Strip symbol tables from PS5 payloads (turn OFF to debug)" ON)

if(TITLEBAR_BUILD_PS5)
    set(TITLEBAR_SDK "$ENV{PS5_PAYLOAD_SDK}")
    if(NOT TITLEBAR_SDK OR NOT EXISTS "${TITLEBAR_SDK}/bin/prospero-cmake")
        message(FATAL_ERROR
            "PS5_PAYLOAD_SDK must point to a PS5 Payload SDK installation")
    endif()

    find_package(Python3 REQUIRED COMPONENTS Interpreter)

    # Neither binary uses exceptions, RTTI, new/delete or STL containers, so
    # drop the C++ unwinder/demangler machinery they would otherwise drag in
    # from libc++abi/libunwind, plus .eh_frame and the symbol tables.
    set(TITLEBAR_LEAN_COMPILE
        $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
        $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
        -fno-unwind-tables
        -fno-asynchronous-unwind-tables)
    set(TITLEBAR_LEAN_LINK -Wl,--build-id=none)
    if(TITLEBAR_STRIP)
        list(APPEND TITLEBAR_LEAN_LINK -Wl,--strip-all)
    endif()
    set(TITLEBAR_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")

    # The ShellUI renderer is the only component newly sourced from PrefBar.
    # The smaller controller uses -Os; the frame-driven renderer stays at -O2.
    add_library(titlebar_shellui SHARED
        src/ps5/shellui_payload/titlebar_shellui.cpp
        src/ps5/shellui_payload/titlebar_shellui_entry.cpp
    )
    set_target_properties(titlebar_shellui PROPERTIES
        OUTPUT_NAME "TitleBar_ShellUI_v${PROJECT_VERSION}"
        PREFIX ""
        SUFFIX ".elf"
        NO_SONAME TRUE
    )
    target_include_directories(titlebar_shellui PRIVATE
        include
        src/ps5/shellui_payload
        "${TITLEBAR_SDK}"
        "${TITLEBAR_SDK}/include"
    )
    target_compile_options(titlebar_shellui PRIVATE
        --target=x86_64-sie-ps5
        -DPS5
        -fPIC
        -fvisibility=hidden
        -march=znver2
        -O2
        -Wall
        -Wextra
        -ffunction-sections
        -fdata-sections
        ${TITLEBAR_LEAN_COMPILE}
    )
    target_link_options(titlebar_shellui PRIVATE
        ${TITLEBAR_LEAN_LINK}
        -Wl,--gc-sections
        -Wl,-Bsymbolic
        -Wl,-e,elf_main
        -Wl,-soname,libTitleBar_ShellUI.so
        -Wl,-z,now
        -Wl,--hash-style=sysv
    )
    target_link_libraries(titlebar_shellui PRIVATE
        kernel_sys
        SceLibcInternal
        SceNet
    )

    set(TITLEBAR_SHELLUI_BLOB_CPP
        "${TITLEBAR_GENERATED_DIR}/titlebar_shellui_blob.cpp")
    add_custom_command(
        OUTPUT "${TITLEBAR_SHELLUI_BLOB_CPP}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${TITLEBAR_GENERATED_DIR}"
        COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/scripts/tools/embed_binary.py"
            "$<TARGET_FILE:titlebar_shellui>"
            "${TITLEBAR_SHELLUI_BLOB_CPP}"
        DEPENDS titlebar_shellui scripts/tools/embed_binary.py
        VERBATIM
    )

    # Metadata-first controller, independent publisher and PS5 integration.
    add_executable(titlebar_controller
        src/ps5/controller/titlebar_controller.cpp
        src/ps5/controller/runtime_log.cpp
        src/ps5/overlay/overlay_service.cpp
        src/ps5/game/game_metadata.cpp
        src/ps5/platform/firmware.cpp
        src/ps5/platform/notification.cpp
        src/ps5/game/game_process.cpp
        src/ps5/injection/shellui_injector.cpp
        src/ps5/injection/shellui_hook_controller.cpp
        src/ps5/injection/stable_shellui_injector.cpp
        src/ps5/injection/remote_call.cpp
        src/ps5/injection/stable_elfldr_bridge.c
        src/ps5/compat/pt.c
        "${TITLEBAR_SHELLUI_BLOB_CPP}"
    )
    set_target_properties(titlebar_controller PROPERTIES
        OUTPUT_NAME "TitleBar_controller_v${PROJECT_VERSION}.elf"
    )
    target_include_directories(titlebar_controller PRIVATE
        include
        src/ps5
        src/ps5/compat
        "${TITLEBAR_SDK}"
        "${TITLEBAR_SDK}/include"
    )
    target_compile_definitions(titlebar_controller PRIVATE TITLEBAR_VERSION="${PROJECT_VERSION}")
    target_compile_options(titlebar_controller PRIVATE
        --target=x86_64-sie-ps5
        -DPS5
        -fPIC
        -fPIE
        -ffunction-sections
        -fdata-sections
        -march=znver2
        -Os
        -Wall
        -Wextra
        ${TITLEBAR_LEAN_COMPILE}
    )
    target_link_options(titlebar_controller PRIVATE
        ${TITLEBAR_LEAN_LINK}
        -Wl,--gc-sections)
    target_link_libraries(titlebar_controller PRIVATE
        kernel_sys
        SceLibcInternal
        SceSystemService
        SceNet
        SceSysmodule
        SceUserService
        SceNetCtl
    )

else()
    include(CTest)
    if(BUILD_TESTING)
        add_executable(titlebar_wire_tests
            scripts/tests/titlebar_wire_selftest.c)
        target_include_directories(titlebar_wire_tests PRIVATE include)
        target_compile_options(titlebar_wire_tests PRIVATE -Wall -Wextra -UNDEBUG)
        add_test(NAME titlebar_wire_tests COMMAND titlebar_wire_tests)

        add_executable(titlebar_touchpad_tests
            scripts/tests/test_touchpad_toggle.cpp)
        target_include_directories(titlebar_touchpad_tests PRIVATE include)
        target_compile_options(titlebar_touchpad_tests PRIVATE -Wall -Wextra -UNDEBUG)
        add_test(NAME titlebar_touchpad_tests COMMAND titlebar_touchpad_tests)

        add_executable(titlebar_notify_tests scripts/tests/test_notify_policy.cpp)
        target_include_directories(titlebar_notify_tests PRIVATE include)
        target_compile_options(titlebar_notify_tests PRIVATE -Wall -Wextra -UNDEBUG)
        add_test(NAME titlebar_notify_tests COMMAND titlebar_notify_tests)

        add_executable(titlebar_icon_tests scripts/tests/test_icon_copy.cpp)
        target_include_directories(titlebar_icon_tests PRIVATE include)
        target_compile_options(titlebar_icon_tests PRIVATE -Wall -Wextra -UNDEBUG)
        add_test(NAME titlebar_icon_tests COMMAND titlebar_icon_tests)

        add_executable(titlebar_hook_protocol_tests
            scripts/tests/test_shellui_hook_protocol.cpp)
        target_include_directories(titlebar_hook_protocol_tests PRIVATE include)
        target_compile_options(titlebar_hook_protocol_tests PRIVATE -Wall -Wextra -UNDEBUG)
        add_test(NAME titlebar_hook_protocol_tests COMMAND titlebar_hook_protocol_tests)

        add_executable(titlebar_crash_strike_tests
            scripts/tests/test_crash_strikes.cpp)
        target_include_directories(titlebar_crash_strike_tests PRIVATE include)
        target_compile_options(titlebar_crash_strike_tests PRIVATE -Wall -Wextra -UNDEBUG)
        add_test(NAME titlebar_crash_strike_tests COMMAND titlebar_crash_strike_tests)
    endif()
endif()

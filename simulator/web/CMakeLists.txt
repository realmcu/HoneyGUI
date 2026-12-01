#
# Copyright (c) 2026, Realtek Semiconductor Corporation
#
# SPDX-License-Identifier: MIT
#

# Browser (WebAssembly) simulator. Build with the Emscripten toolchain:
#
#   emcmake cmake -S simulator/web -B simulator/web/build -G Ninja
#   cmake --build simulator/web/build
#
# Produces gui.js (with the wasm embedded). Run
# "python simulator/web/pack_files.py" once, then open
# simulator/web/index.html by double-clicking it.
#
# The demo is selected the same way as simulator/win32, through
# simulator/web/.config. simulator/web/files.json lists the runtime files the
# demo reads (its romfs image); update it and re-run pack_files.py after
# selecting a different demo.
#
# Options:
#   WEB_SIM_CONFIG       .config to use instead of simulator/web/.config, for
#                        example simulator/web/.config_engine (all widgets and
#                        the HML runtime, no demo app, no letter_shell which
#                        needs a GNU linker script). With the HML runtime the
#                        engine can also run designer HML directly, without a
#                        compiled project (web_sim_load_hml(), see web_sim.h).
#   WEB_SIM_MAIN_MODULE  build the engine as a main module that can load a
#                        project compiled separately as a side module at run
#                        time (-sSIDE_MODULE). Implies position independent
#                        code and a separate gui.wasm.
#   WEB_SIM_SOURCE_PREFIX_MAP
#                        directory to strip from __FILE__ and macro paths, so
#                        the same source builds the same engine wherever the
#                        checkout is (main module only; see
#                        scripts/build-web-engine.js).

cmake_minimum_required(VERSION 3.13)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_EXTENSIONS ON)
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_EXTENSIONS ON)

project(HoneyGUI_web_sim)

if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "simulator/web must be configured with the Emscripten toolchain (emcmake cmake ...)")
endif()

# An unoptimized Asyncify build is much larger and slower, so optimize when no
# build type is given. Not the Release type: its NDEBUG would turn off assert(),
# unlike simulator/win32. Pass -DCMAKE_BUILD_TYPE=Debug for debugging.
if(NOT CMAKE_BUILD_TYPE)
    add_compile_options(-O2)
    add_link_options(-O2)
endif()

set(WEB_SIM_CONFIG "${CMAKE_SOURCE_DIR}/.config" CACHE FILEPATH
    ".config that selects the widgets and the demo app")
option(WEB_SIM_MAIN_MODULE "Build the engine as a main module for run-time loaded projects" OFF)

find_package(Python3 COMPONENTS Interpreter REQUIRED)

set(WEB_SIM_CONFIG_CMAKE ${CMAKE_BINARY_DIR}/config.cmake)

execute_process(
    COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_SOURCE_DIR}/../../tool/convert_dot_config_to.py
            ${WEB_SIM_CONFIG}
            ${WEB_SIM_CONFIG_CMAKE}
    RESULT_VARIABLE result
    ERROR_VARIABLE error_output
)
if(result)
    message(FATAL_ERROR "Python script failed with error: ${error_output}")
endif()

include(${WEB_SIM_CONFIG_CMAKE})

set(GUI_PLATFORM_SIMULATOR ON)
set(GUI_BASE_PATH "${CMAKE_CURRENT_SOURCE_DIR}")

set(GUI_TARGET_NAME gui)

if(WEB_SIM_MAIN_MODULE)
    # Side modules are position independent, so the engine they link against
    # at run time must be too.
    add_compile_options(-fPIC)
    # __FILE__ and asserted paths name the build tree. Strip it, so an engine
    # built from a checkout in another directory is identical (web_sim.js and
    # the designer ship the built engine in their repositories).
    if(DEFINED WEB_SIM_SOURCE_PREFIX_MAP)
        add_compile_options(
            "-ffile-prefix-map=${WEB_SIM_SOURCE_PREFIX_MAP}="
            "-fmacro-prefix-map=${WEB_SIM_SOURCE_PREFIX_MAP}=")
    endif()
endif()

add_executable(${GUI_TARGET_NAME} main.c)

target_compile_definitions(${GUI_TARGET_NAME} PRIVATE _HONEYGUI_SIMULATOR_)

add_subdirectory(../../realgui realgui)

# example/ is a submodule. Without it the build is engine-only, which is a
# valid configuration but must not pass silently: a .config that selects a demo
# would otherwise link an engine-only binary that looks like a success.
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../../example/CMakeLists.txt)
    add_subdirectory(../../example example)
else()
    message(WARNING "example/ is empty, so no demo will be built. "
                    "Run 'git submodule update --init' to get the demos.")
endif()
add_subdirectory(port port)

get_property(GUI_BINARY_RESOURCES GLOBAL PROPERTY GUI_BINARY_RESOURCES)
if(GUI_BINARY_RESOURCES)
    target_link_libraries(${GUI_TARGET_NAME} PRIVATE ${GUI_BINARY_RESOURCES})
endif()

# Asyncify lets gui_thread_mdelay() yield to the browser from inside the
# GUI server loop (see port/gui_port_os.c).
target_link_options(${GUI_TARGET_NAME} PRIVATE
    -sASYNCIFY=1
    -sASYNCIFY_STACK_SIZE=65536
    -sALLOW_MEMORY_GROWTH=1
    -sINITIAL_MEMORY=64MB
    -sSTACK_SIZE=1MB
    -sMODULARIZE=1
    -sEXPORT_NAME=createHoneyGUI
    -sEXPORTED_RUNTIME_METHODS=FS,HEAPU8,callMain,ccall,UTF8ToString
    -sINVOKE_RUN=0
    -sFORCE_FILESYSTEM=1
    -sENVIRONMENT=web,worker,node
)

if(WEB_SIM_MAIN_MODULE)
    # Keep every engine symbol exported: the project module is linked against
    # them at load time, and the linker cannot know which it will use.
    target_link_options(${GUI_TARGET_NAME} PRIVATE
        -sMAIN_MODULE=1
        -sEXPORTED_RUNTIME_METHODS=FS,HEAPU8,callMain,ccall,UTF8ToString,loadDynamicLibrary)

    # "cmake --install" collects what a host page needs: the module and
    # web_sim.js in engine/, and in include/ the headers a project is compiled
    # against to run as a side module.
    include(${CMAKE_CURRENT_SOURCE_DIR}/../../lib/install_headers.cmake)
    # Projects written for the desktop simulator export shell commands, so
    # they include shell.h. The engine has no letter_shell (it needs a GNU
    # linker script), but such a project must still compile.
    file(GLOB WEB_SIM_SHELL_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/../../realgui/3rd/letter_shell/*.h)
    install(FILES ${WEB_SIM_SHELL_HEADERS} DESTINATION include)
    # A project compiled against the engine can also call the API web_sim.js
    # uses, so web_sim.h ships with the headers.
    install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/port/web_sim.h DESTINATION include)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/gui.js ${CMAKE_CURRENT_BINARY_DIR}/gui.wasm
                  ${CMAKE_CURRENT_SOURCE_DIR}/web_sim.js
            DESTINATION engine)
else()
    # SINGLE_FILE embeds the .wasm in gui.js. Browsers refuse to fetch a
    # separate .wasm file for pages opened from disk (file://), and embedding
    # it is what lets index.html work by double-clicking it. Emscripten 4.0.18
    # and later embed it as UTF-8 text rather than base64, so a page that
    # loads gui.js must be decoded as UTF-8 (index.html declares it); in any
    # other encoding the wasm fails to compile.
    target_link_options(${GUI_TARGET_NAME} PRIVATE -sSINGLE_FILE=1)
endif()

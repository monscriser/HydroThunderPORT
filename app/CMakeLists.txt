cmake_minimum_required(VERSION 3.25)

if(POLICY CMP0091)
    cmake_policy(SET CMP0091 NEW)
endif()

option(HTRECOMP_STATIC_MSVC_RUNTIME
    "Link Windows MSVC-ABI builds with the static Visual C++ runtime"
    ON)
if(HTRECOMP_STATIC_MSVC_RUNTIME)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

project(hydrothunder VERSION 1.0.0 LANGUAGES CXX)

set(HT_CPU_ARCH "x86-64" CACHE STRING "CPU target; use znver4 for ROG Ally Z1 Extreme")
set(HT_CPU_TUNE "generic" CACHE STRING "Scheduling target; znver4 for ROG Ally Z1 Extreme")
set(HT_GENERATED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/generated-updated" CACHE PATH "Recompiled code for the exact executable revision")
option(HT_STARTUP_TRACE "Write synchronous startup diagnostics" OFF)
option(HT_D3D_PROBE "Count Hydro Direct3D entry points on the Legacy backend" OFF)
option(HT_D3D_OBSERVER_PROBE "Count Xenos draw packets through the patched SDK observer" OFF)
set(HT_NXR_TRACE_DIR "" CACHE PATH "NativeXRenderer source for a diagnostic trace on Vulkan Legacy")
set(HT_NXR_XESS_INCLUDE_DIR "" CACHE PATH "Optional Intel XeSS SDK include directory for Windows Vulkan Native")
set(HT_NXR_DLSS_DIR "" CACHE PATH "Optional NVIDIA DLSS SDK for Windows Vulkan Native: include/ and nvsdk_ngx_s.lib")

if(WIN32)
    enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(CMAKE_SYSTEM_PROCESSOR MATCHES "AMD64|x86_64")
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        add_compile_options(-march=${HT_CPU_ARCH} -mtune=${HT_CPU_TUNE} -mssse3)
    endif()
    set(SNAPPY_REQUIRE_AVX OFF CACHE BOOL "Do not require AVX" FORCE)
    set(SNAPPY_REQUIRE_AVX2 OFF CACHE BOOL "Do not require AVX2" FORCE)
    set(SNAPPY_HAVE_SSSE3 0 CACHE INTERNAL "Keep Snappy scalar" FORCE)
    set(SNAPPY_HAVE_X86_CRC32 0 CACHE INTERNAL "Keep Snappy scalar" FORCE)
    set(SNAPPY_HAVE_BMI2 0 CACHE INTERNAL "Keep Snappy scalar" FORCE)
endif()

set(REXSDK_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rexglue-sdk"
    CACHE PATH "Path to the rexglue SDK source tree")
set(HT_GAME_DATA_ROOT
    "${CMAKE_CURRENT_SOURCE_DIR}/game_data"
    CACHE PATH "Path to an extracted Hydro Thunder retail game dump")

file(TO_CMAKE_PATH "${CMAKE_CURRENT_SOURCE_DIR}" HT_SOURCE_DIR_CONFIG)
file(TO_CMAKE_PATH "${HT_GAME_DATA_ROOT}" HT_GAME_DATA_ROOT_CONFIG)

set(HT_CODEGEN_ARGS "")
# hydrothunder_overrides.toml is listed as well as the generated functions file:
# it carries top-level scalars (setjmp_address) that live outside [functions],
# and tools/curate_function_config.py only merges the [functions] table across.
# Its [functions] entries therefore appear twice; merge semantics are last-wins
# with identical values, so that is harmless.
set(HT_FUNCTION_CONFIG_INCLUDES
    "  \"${HT_SOURCE_DIR_CONFIG}/config/hydrothunder_functions.toml\",\n  \"${HT_SOURCE_DIR_CONFIG}/config/hydrothunder_overrides.toml\",")
find_package(Python3 REQUIRED COMPONENTS Interpreter)

file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/manifests")

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/manifests/hydrothunder.toml.in
    ${CMAKE_CURRENT_BINARY_DIR}/manifests/hydrothunder.toml
    @ONLY
)

set(REXGLUE_ENABLE_TRACY OFF CACHE BOOL "Disable Tracy instrumentation for normal builds" FORCE)
set(REXGLUE_ENABLE_PERF_COUNTERS OFF CACHE BOOL "Enable lightweight rexglue perf counter instrumentation")

# Include rexglue targets
add_subdirectory("${REXSDK_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/rexglue-sdk")
if(MINGW)
    # The runtime loader expects rexgpu-xenos.dll on Windows, including MinGW.
    set_target_properties(rexgpu-xenos PROPERTIES PREFIX "")
endif()

include(cmake/CodegenTargets.cmake)

set(HT_SOURCES
    src/main.cpp
    src/ht_fps_overlay.cpp
    src/ht_setup.cpp
    src/ht_setup_wizard.cpp
    src/ht_launcher_view.cpp
    src/ht_content_install.cpp
    src/ht_lan_transport.cpp
    src/ht_lan_xam.cpp
)
if(HT_D3D_PROBE)
    if(NOT EXISTS "${HT_GENERATED_DIR}/sources.cmake")
        message(FATAL_ERROR "HT_D3D_PROBE requires code generated from the updated Hydro Thunder XEX")
    endif()
    list(APPEND HT_SOURCES src/ht_d3d_probe.cpp)
endif()
if(HT_D3D_OBSERVER_PROBE AND NOT HT_D3D_PROBE)
    message(FATAL_ERROR "HT_D3D_OBSERVER_PROBE requires HT_D3D_PROBE")
endif()

add_executable(ht-import src/ht_import_main.cpp src/ht_setup.cpp src/ht_content_install.cpp)
if(WIN32)
  add_executable(ht-launcher WIN32 src/ht_launcher_main.cpp resources/htrecomp.rc)
  add_executable(ht-game WIN32 src/ht_launcher_main.cpp resources/htrecomp.rc)
  target_compile_definitions(ht-game PRIVATE HT_DIRECT_ENTRY=1)
  if(MINGW)
    target_link_options(ht-launcher PRIVATE -municode -static)
    target_link_options(ht-game PRIVATE -municode -static)
  endif()
else()
  add_executable(ht-launcher src/ht_launcher_main.cpp)
  # The updater runs a copy of it outside the AppImage.
  target_link_options(ht-launcher PRIVATE -static-libstdc++ -static-libgcc)
endif()
target_link_libraries(ht-import PRIVATE rex::runtime)
if(WIN32)
  target_sources(ht-import PRIVATE resources/htrecomp.rc)
  target_link_libraries(ht-import PRIVATE comdlg32 bcrypt winhttp)
endif()

# Executable icon. enable_language(RC) is set above; the .rc references
# icon.ico relative to its own directory.
if(WIN32)
    list(APPEND HT_SOURCES resources/htrecomp.rc)
endif()

if(WIN32)
    add_executable(hydrothunder WIN32 ${HT_SOURCES})
else()
    add_executable(hydrothunder ${HT_SOURCES})
endif()

target_include_directories(hydrothunder PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_BINARY_DIR}/include
    ${REXSDK_DIR}/thirdparty/imgui
    ${CMAKE_CURRENT_BINARY_DIR}/third_party/rexglue-sdk/include
)

if(EXISTS "${HT_GENERATED_DIR}/sources.cmake")
    include("${HT_GENERATED_DIR}/sources.cmake")
    add_library(ht_guest OBJECT ${GENERATED_SOURCES})
    target_link_libraries(ht_guest PRIVATE rex::runtime)
    target_include_directories(ht_guest PRIVATE "${HT_GENERATED_DIR}")
    rexglue_apply_target_settings(ht_guest)
    target_compile_options(ht_guest PRIVATE -fno-strict-aliasing -ffp-model=strict -fno-char8_t)
    if(EXISTS "${HT_GENERATED_DIR}/hydrothunder_pch.h")
        target_precompile_headers(ht_guest PRIVATE "${HT_GENERATED_DIR}/hydrothunder_pch.h")
    endif()
    if(WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(ht_guest PRIVATE -fasync-exceptions)
    endif()
    # Profile-guided optimization of the recompiled game code only (the game thread).
    # GEN: instrumented build that writes HT_PGO profiles; USE: build with HT_PGO_PROFILE.
    # PGO changes code layout/inlining choices, never what the code computes.
    set(HT_PGO "OFF" CACHE STRING "OFF, GEN or USE")
    set(HT_PGO_PROFILE "" CACHE FILEPATH "Merged .profdata for HT_PGO=USE")
    if(HT_PGO STREQUAL "GEN")
        target_compile_options(ht_guest PRIVATE -fprofile-instr-generate)
        target_link_options(hydrothunder PRIVATE -fprofile-instr-generate)
        target_compile_definitions(hydrothunder PRIVATE HT_PGO_GEN=1)
    elseif(HT_PGO STREQUAL "USE")
        target_compile_options(ht_guest PRIVATE "-fprofile-instr-use=${HT_PGO_PROFILE}"
            -Wno-profile-instr-unprofiled -Wno-profile-instr-out-of-date -Wno-backend-plugin)
    endif()
    target_link_libraries(hydrothunder PRIVATE ht_guest)
    target_include_directories(hydrothunder PRIVATE "${HT_GENERATED_DIR}")
else()
    message(STATUS "generated/sources.cmake not found; run the generate-all target before building")
endif()

target_link_libraries(hydrothunder PRIVATE rex::runtime)
if(WIN32)
    target_link_libraries(hydrothunder PRIVATE ws2_32 iphlpapi)  # LAN play
endif()
if(HT_NXR_TRACE_DIR)
    if(HT_D3D_PROBE)
        message(FATAL_ERROR "The NativeXRenderer plugin replaces HT_D3D_PROBE")
    endif()
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    # The renderer has a profile of its own, of real races (tools/wsl/build_plugin_pgo.sh). For what is added from here on.
    set(HT_RENDERER_PGO "OFF" CACHE STRING "OFF, GEN or USE")
    set(HT_RENDERER_PROFILE "" CACHE FILEPATH "Merged .profdata for HT_RENDERER_PGO=USE")
    if(HT_RENDERER_PGO STREQUAL "GEN")
        add_compile_options(-fprofile-generate -DHT_PLUGIN_PGO_GEN=1)
    elseif(HT_RENDERER_PGO STREQUAL "USE")
        add_compile_options("-fprofile-use=${HT_RENDERER_PROFILE}" -Wno-profile-instr-unprofiled -Wno-profile-instr-out-of-date -Wno-backend-plugin)
    endif()
    add_subdirectory("${HT_NXR_TRACE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/native-x-renderer")
    if(WIN32 AND HT_NXR_XESS_INCLUDE_DIR)
        if(NOT EXISTS "${HT_NXR_XESS_INCLUDE_DIR}/xess/xess.h" OR
           NOT EXISTS "${HT_NXR_XESS_INCLUDE_DIR}/xess/xess_vk.h")
            message(FATAL_ERROR "HT_NXR_XESS_INCLUDE_DIR must contain xess/xess.h and xess/xess_vk.h")
        endif()
        target_include_directories(native_x_renderer PRIVATE "${HT_NXR_XESS_INCLUDE_DIR}")
        target_compile_definitions(native_x_renderer PRIVATE NATIVE_X_RENDERER_XESS=1)
    endif()
    if(WIN32 AND HT_NXR_DLSS_DIR)
        if(NOT EXISTS "${HT_NXR_DLSS_DIR}/include/nvsdk_ngx_vk.h" OR NOT EXISTS "${HT_NXR_DLSS_DIR}/nvsdk_ngx_s.lib")
            message(FATAL_ERROR "HT_NXR_DLSS_DIR must contain include/nvsdk_ngx_vk.h and nvsdk_ngx_s.lib")
        endif()
        target_include_directories(native_x_renderer PRIVATE "${HT_NXR_DLSS_DIR}/include")
        target_compile_definitions(native_x_renderer PRIVATE NATIVE_X_RENDERER_NGX=1)
        # The library is made with MSVC: what it asks of MSVC's runtime is in msvc_runtime.cpp, and the names of that
        # runtime's own libraries, written in it, are answered with empty ones.
        target_sources(native_x_renderer PRIVATE "${HT_NXR_TRACE_DIR}/src/msvc_runtime.cpp")
        set_source_files_properties("${HT_NXR_TRACE_DIR}/src/msvc_runtime.cpp" TARGET_DIRECTORY native_x_renderer
            PROPERTIES COMPILE_OPTIONS "-fno-emulated-tls")
        foreach(_name libcpmt LIBCMT OLDNAMES)
            file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/ngx-msvc/lib${_name}.a" "!<arch>\n")
        endforeach()
        target_link_directories(native_x_renderer INTERFACE "${CMAKE_CURRENT_BINARY_DIR}/ngx-msvc")
        target_link_libraries(native_x_renderer PRIVATE "${HT_NXR_DLSS_DIR}/nvsdk_ngx_s.lib" shlwapi version crypt32 wintrust bcrypt)
    endif()
    # Strip DiligentCore's unconditional -mavx2 on x86_64 so rexgpu-native stays on baseline x86-64+SSSE3.
    if(TARGET Diligent-BuildSettings)
        get_target_property(_diligent_opts Diligent-BuildSettings INTERFACE_COMPILE_OPTIONS)
        if(_diligent_opts)
            string(REPLACE "-mavx2" "" _diligent_opts "${_diligent_opts}")
            set_target_properties(Diligent-BuildSettings PROPERTIES INTERFACE_COMPILE_OPTIONS "${_diligent_opts}")
        endif()
    endif()
    # Build NativeXRenderer + DiligentCore inside its own GPU plugin shared library
    # (rexgpu-native.dll / librexgpu-native.so) so Legacy (rexgpu-xenos) stays independent.
    add_library(rexgpu-native SHARED src/ht_native_plugin.cpp)
    if(MINGW)
        set_target_properties(rexgpu-native PROPERTIES PREFIX "")
    endif()
    target_include_directories(rexgpu-native PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${HT_NXR_TRACE_DIR}/include
    )
    target_link_libraries(rexgpu-native PRIVATE native_x_renderer::native_x_renderer rex::runtime)
    if(HT_RENDERER_PGO STREQUAL "GEN")
        target_link_options(rexgpu-native PRIVATE -fprofile-generate)
    endif()
    target_sources(hydrothunder PRIVATE src/ht_nxr_trace.cpp)
    target_include_directories(hydrothunder PRIVATE ${HT_NXR_TRACE_DIR}/include)
    target_compile_definitions(hydrothunder PRIVATE HT_NXR_TRACE=1)
endif()
target_compile_definitions(hydrothunder PRIVATE HT_STARTUP_TRACE=$<BOOL:${HT_STARTUP_TRACE}>)
if(HT_D3D_OBSERVER_PROBE)
    target_compile_definitions(hydrothunder PRIVATE HT_D3D_OBSERVER_PROBE=1)
endif()
# Written in the program and compared by the updater (app/src/ht_version.h). tools/wsl/build_lab.sh gives them. Not to the
# resources, whose compiler loses the quotes: those take the version of ht_version.h (checked by package_200.py).
foreach(_name HT_BUILD_VERSION HT_BUILD_ID)
    set(${_name} "" CACHE STRING "Empty: the value of ht_version.h")
    if(NOT "${${_name}}" STREQUAL "")
        target_compile_definitions(hydrothunder PRIVATE "$<$<COMPILE_LANGUAGE:C,CXX>:${_name}=\"${${_name}}\">")
        target_compile_definitions(ht-import PRIVATE "$<$<COMPILE_LANGUAGE:C,CXX>:${_name}=\"${${_name}}\">")
    endif()
endforeach()
# Measuring build: records a play session, per track (app/src/ht_diag.h). Never ON for a release.
option(HT_DIAG "Per-track performance telemetry build" OFF)
if(HT_DIAG)
    target_compile_definitions(hydrothunder PRIVATE HT_DIAG_BUILD=1)
endif()
# rexglue SDK provides a helper to apply standard config to the host target
if(COMMAND rexglue_configure_target)
    rexglue_configure_target(hydrothunder GPU_PLUGINS xenos)
endif()

if(WIN32)
    # winmm: timeBeginPeriod, used to fix guest vblank pacing (see src/main.cpp)
    target_link_libraries(hydrothunder PRIVATE comdlg32 bcrypt winhttp d3dcompiler gdiplus winmm)
    if(MINGW)
        target_link_options(hydrothunder PRIVATE -municode)
    endif()
endif()

add_custom_target(ht_stage_runtime_library
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:hydrothunder>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:rexruntime>"
        "$<TARGET_FILE_DIR:hydrothunder>"
    DEPENDS rexruntime
    VERBATIM
)
add_dependencies(hydrothunder ht_stage_runtime_library)

if(MSVC)
    target_compile_options(hydrothunder PRIVATE /utf-8)
else()
    target_compile_options(hydrothunder PRIVATE -finput-charset=UTF-8 -fexec-charset=UTF-8)
endif()

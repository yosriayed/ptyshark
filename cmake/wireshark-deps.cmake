# SPDX-License-Identifier: GPL-2.0-or-later
#
# Wireshark sub-build integration for wireshark-tui.
#
# Configures an unmodified Wireshark source tree into a sub-build via
# cmake/wireshark-export.cmake and imports Wireshark::TuiBridge, keeping the
# IDE project tree, Git root, compile_commands.json, qmlls, targets, and CTest
# scoped to wireshark-tui.

option(WSTUI_USE_LOCAL_SIBLINGS
    "Auto-discover sibling ../wireshark and ../qmltui checkouts" ON)
option(WSTUI_AUTO_FETCH_WIRESHARK
    "Automatically clone Wireshark from versions.env if no local checkout is found" ON)
option(WSTUI_BUILD_TSHARK
    "Build tshark in the Wireshark sub-build (required for wireshark_tui_models test)"
    ${ENABLE_WIRESHARK_TUI_TESTS})
option(WSTUI_ALWAYS_BUILD_WIRESHARK
    "Re-check Wireshark's build graph on every wstui build (useful when editing Wireshark)"
    OFF)
option(WSTUI_RECONFIGURE_WIRESHARK
    "Force re-configuring the Wireshark sub-build on the next CMake configure"
    OFF)
option(ENABLE_WERROR
    "Treat compiler warnings as errors" ON)

set(WIRESHARK_SOURCE_DIR "" CACHE PATH
    "Path to the unmodified Wireshark source tree (auto-discovered if empty)")
set(WIRESHARK_BUILD_DIR "" CACHE PATH
    "Path to the Wireshark build directory (defaults to <build>/wireshark; point at an existing Wireshark build to reuse compiled libraries)")
set(WIRESHARK_CMAKE_ARGS "" CACHE STRING
    "Extra semicolon-separated CMake arguments passed when configuring the Wireshark sub-build")
set(WSTUI_QTCORE_MODELS_PATCH "${CMAKE_CURRENT_SOURCE_DIR}/patches/wireshark-qtcore-models.patch"
    CACHE FILEPATH "Patch file applied in a build-dir overlay when building against vanilla upstream Wireshark")

set(WIRESHARK_GIT_REPOSITORY
    "${WSTUI_DEFAULT_WIRESHARK_GIT_URL}"
    CACHE STRING "Wireshark git repository URL used when WSTUI_AUTO_FETCH_WIRESHARK=ON")
set(WIRESHARK_GIT_TAG
    "${WSTUI_DEFAULT_WIRESHARK_GIT_REF}"
    CACHE STRING "Wireshark git branch, tag, or commit used when WSTUI_AUTO_FETCH_WIRESHARK=ON")

function(_wstui_clone_wireshark url ref dest_dir)
    find_package(Git REQUIRED)
    message(STATUS "Cloning Wireshark (${url} @ ${ref}) into ${dest_dir}...")
    file(REMOVE_RECURSE "${dest_dir}")
    get_filename_component(_parent_dir "${dest_dir}" DIRECTORY)
    file(MAKE_DIRECTORY "${_parent_dir}")

    set(_is_sha FALSE)
    string(LENGTH "${ref}" _ref_len)
    if(_ref_len EQUAL 40 AND "${ref}" MATCHES "^[0-9a-fA-F]+$")
        set(_is_sha TRUE)
    endif()

    if(NOT _is_sha)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" clone --depth 1 --branch "${ref}" "${url}" "${dest_dir}"
            RESULT_VARIABLE _rc
        )
        if(_rc EQUAL 0)
            return()
        endif()
        file(REMOVE_RECURSE "${dest_dir}")
    endif()

    execute_process(COMMAND "${GIT_EXECUTABLE}" init "${dest_dir}" RESULT_VARIABLE _rc)
    if(NOT _rc EQUAL 0)
        message(FATAL_ERROR "Failed to git init ${dest_dir}")
    endif()
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${dest_dir}" remote add origin "${url}"
        RESULT_VARIABLE _rc
    )
    if(NOT _rc EQUAL 0)
        message(FATAL_ERROR "Failed to add git remote ${url}")
    endif()
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${dest_dir}" fetch --depth 1 origin "${ref}"
        RESULT_VARIABLE _rc
    )
    if(_rc EQUAL 0)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -C "${dest_dir}" checkout --detach FETCH_HEAD
            RESULT_VARIABLE _rc
        )
        if(_rc EQUAL 0)
            return()
        endif()
    endif()

    # Fallback for remotes that disallow shallow fetch by raw SHA
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${dest_dir}" fetch origin
        RESULT_VARIABLE _rc
    )
    if(NOT _rc EQUAL 0)
        message(FATAL_ERROR "Failed to fetch Wireshark from ${url}")
    endif()
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${dest_dir}" checkout --detach "${ref}"
        RESULT_VARIABLE _rc
    )
    if(NOT _rc EQUAL 0)
        message(FATAL_ERROR "Failed to checkout Wireshark ref ${ref}")
    endif()
endfunction()

# 1. Resolve WIRESHARK_SOURCE_DIR
set(_wstui_ws_src "${WIRESHARK_SOURCE_DIR}")
if(NOT _wstui_ws_src AND DEFINED ENV{WIRESHARK_SRC} AND NOT "$ENV{WIRESHARK_SRC}" STREQUAL "")
    set(_wstui_ws_src "$ENV{WIRESHARK_SRC}")
endif()
if(NOT _wstui_ws_src AND WSTUI_USE_LOCAL_SIBLINGS
   AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../wireshark/CMakeLists.txt")
    get_filename_component(_wstui_ws_src "${CMAKE_CURRENT_SOURCE_DIR}/../wireshark" ABSOLUTE)
endif()
if(NOT _wstui_ws_src AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/wireshark/CMakeLists.txt")
    set(_wstui_ws_src "${CMAKE_CURRENT_SOURCE_DIR}/third_party/wireshark")
endif()
if(NOT _wstui_ws_src)
    if(WSTUI_AUTO_FETCH_WIRESHARK AND WIRESHARK_GIT_REPOSITORY AND WIRESHARK_GIT_TAG)
        set(_wstui_ws_src "${CMAKE_CURRENT_SOURCE_DIR}/third_party/wireshark")
        _wstui_clone_wireshark("${WIRESHARK_GIT_REPOSITORY}" "${WIRESHARK_GIT_TAG}" "${_wstui_ws_src}")
    else()
        message(FATAL_ERROR
            "Wireshark source tree not found. Set -DWIRESHARK_SOURCE_DIR=/path/to/wireshark, "
            "place a checkout at ../wireshark or third_party/wireshark, or enable "
            "-DWSTUI_AUTO_FETCH_WIRESHARK=ON.")
    endif()
endif()
get_filename_component(_wstui_ws_src "${_wstui_ws_src}" ABSOLUTE)
if(NOT EXISTS "${_wstui_ws_src}/CMakeLists.txt")
    message(FATAL_ERROR "Wireshark CMakeLists.txt not found at: ${_wstui_ws_src}")
endif()
if(NOT EXISTS "${_wstui_ws_src}/epan/cfile.h"
   OR NOT EXISTS "${_wstui_ws_src}/ui/qt/models/packet_list_proxy_model.h")
    message(FATAL_ERROR
        "Wireshark source at ${_wstui_ws_src} does not appear to be Wireshark >= 4.7 "
        "(missing epan/cfile.h or ui/qt/models/packet_list_proxy_model.h).")
endif()
set(_wstui_ws_has_native_qtcore FALSE)
if(EXISTS "${_wstui_ws_src}/ui/qt/models/CMakeLists.txt")
    set(_wstui_ws_has_native_qtcore TRUE)
endif()
set(_wstui_ws_patch_file "${WSTUI_QTCORE_MODELS_PATCH}")
if(NOT _wstui_ws_has_native_qtcore AND NOT EXISTS "${_wstui_ws_patch_file}")
    message(FATAL_ERROR
        "Wireshark source at ${_wstui_ws_src} does not contain ui/qt/models/CMakeLists.txt "
        "and overlay patch was not found at: ${_wstui_ws_patch_file}")
endif()

# 2. Resolve WIRESHARK_BUILD_DIR
if(WIRESHARK_BUILD_DIR)
    get_filename_component(_wstui_ws_build "${WIRESHARK_BUILD_DIR}" ABSOLUTE)
else()
    set(_wstui_ws_build "${CMAKE_BINARY_DIR}/wireshark")
endif()

# Detect whether Wireshark's build dir lives inside our build tree.
file(RELATIVE_PATH _ws_build_rel "${CMAKE_BINARY_DIR}" "${_wstui_ws_build}")
set(_wstui_ws_build_is_internal FALSE)
if(NOT _ws_build_rel MATCHES "^\\.\\." AND NOT IS_ABSOLUTE "${_ws_build_rel}")
    set(_wstui_ws_build_is_internal TRUE)
endif()

# Guard against accidentally pointing WIRESHARK_BUILD_DIR at wireshark-tui's own build dir.
if(_wstui_ws_build STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "WIRESHARK_BUILD_DIR must be a separate directory from CMAKE_BINARY_DIR (${CMAKE_BINARY_DIR}).")
endif()

set(_wstui_ws_export_hook "${CMAKE_CURRENT_SOURCE_DIR}/cmake/wireshark-export.cmake")
set(_wstui_ws_bridge_file "${_wstui_ws_build}/WiresharkTuiBridge.cmake")
set(_wstui_ws_sig_file "${_wstui_ws_build}/.wstui_bridge_signature.txt")
set(_wstui_ws_managed_marker "${_wstui_ws_build}/.wstui_managed")

# Detect an external, pre-configured Wireshark build directory so we do not
# clobber the user's cached Wireshark options (e.g. BUILD_wireshark=ON).
set(_wstui_ws_is_external_existing FALSE)
if(NOT _wstui_ws_build_is_internal
   AND EXISTS "${_wstui_ws_build}/CMakeCache.txt"
   AND NOT EXISTS "${_wstui_ws_managed_marker}")
    set(_wstui_ws_is_external_existing TRUE)
endif()

set(_wstui_ws_build_type "${CMAKE_BUILD_TYPE}")
if(NOT GENERATOR_IS_MULTI_CONFIG AND NOT _wstui_ws_build_type)
    set(_wstui_ws_build_type "RelWithDebInfo")
endif()

file(SHA256 "${_wstui_ws_export_hook}" _wstui_export_sha)
file(SHA256 "${_wstui_ws_src}/CMakeLists.txt" _wstui_ws_cmake_sha)
set(_wstui_patch_sha "native")
set(_wstui_overlay_inputs_sha "")
if(NOT _wstui_ws_has_native_qtcore)
    file(SHA256 "${_wstui_ws_patch_file}" _wstui_patch_sha)
    foreach(_rel IN ITEMS
        ui/qt/models/packet_list_model.h
        ui/qt/models/packet_list_model.cpp
        ui/qt/models/packet_list_proxy_model.h
        ui/qt/models/packet_list_proxy_model.cpp
        ui/qt/models/packet_list_record.h
        ui/qt/models/proto_tree_model.h
        ui/qt/models/proto_tree_model.cpp
        ui/qt/utils/field_information.h
        ui/qt/utils/field_information.cpp
        ui/qt/utils/idata_printable.h
    )
        if(EXISTS "${_wstui_ws_src}/${_rel}")
            file(SHA256 "${_wstui_ws_src}/${_rel}" _fsha)
            string(APPEND _wstui_overlay_inputs_sha "${_fsha}")
        endif()
    endforeach()
    string(SHA256 _wstui_overlay_inputs_sha "${_wstui_overlay_inputs_sha}")
endif()
set(_wstui_expected_sig
    "src=${_wstui_ws_src}\nbuild=${_wstui_ws_build}\next=${_wstui_ws_is_external_existing}\ngen=${CMAKE_GENERATOR}\ntype=${_wstui_ws_build_type}\ncc=${CMAKE_C_COMPILER}\ncxx=${CMAKE_CXX_COMPILER}\nqt6=${Qt6_DIR}\nwerror=${ENABLE_WERROR}\ntshark=${WSTUI_BUILD_TSHARK}\nextra=${WIRESHARK_CMAKE_ARGS}\nhook=${_wstui_export_sha}\nwscmake=${_wstui_ws_cmake_sha}\nnative_qtcore=${_wstui_ws_has_native_qtcore}\npatch=${_wstui_patch_sha}\noverlay_in=${_wstui_overlay_inputs_sha}\n"
)

set(_wstui_need_ws_configure TRUE)
if(NOT WSTUI_RECONFIGURE_WIRESHARK
   AND EXISTS "${_wstui_ws_bridge_file}"
   AND EXISTS "${_wstui_ws_sig_file}")
    file(READ "${_wstui_ws_sig_file}" _wstui_existing_sig)
    if(_wstui_existing_sig STREQUAL _wstui_expected_sig)
        set(_wstui_need_ws_configure FALSE)
    endif()
endif()

if(_wstui_need_ws_configure)
    message(STATUS "Configuring Wireshark sub-build (${_wstui_ws_src} -> ${_wstui_ws_build})...")
    set(_ws_cfg_args
        -S "${_wstui_ws_src}"
        -B "${_wstui_ws_build}"
        "-DCMAKE_PROJECT_INCLUDE=${_wstui_ws_export_hook}"
    )
    if(NOT _wstui_ws_has_native_qtcore)
        list(APPEND _ws_cfg_args "-DWSTUI_QTCORE_MODELS_PATCH=${_wstui_ws_patch_file}")
    endif()

    if(_wstui_ws_is_external_existing)
        # Preserve the existing Wireshark build's generator and build options;
        # only inject the export hook (plus any explicit WIRESHARK_CMAKE_ARGS).
        if(Qt6_DIR)
            list(APPEND _ws_cfg_args "-DQt6_DIR=${Qt6_DIR}")
        endif()
    else()
        list(APPEND _ws_cfg_args -G "${CMAKE_GENERATOR}")
        if(CMAKE_GENERATOR_PLATFORM)
            list(APPEND _ws_cfg_args -A "${CMAKE_GENERATOR_PLATFORM}")
        endif()
        if(CMAKE_GENERATOR_TOOLSET)
            list(APPEND _ws_cfg_args -T "${CMAKE_GENERATOR_TOOLSET}")
        endif()
        if(CMAKE_MAKE_PROGRAM)
            list(APPEND _ws_cfg_args "-DCMAKE_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}")
        endif()
        if(CMAKE_TOOLCHAIN_FILE)
            list(APPEND _ws_cfg_args "-DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE}")
        endif()
        if(CMAKE_C_COMPILER)
            list(APPEND _ws_cfg_args "-DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}")
        endif()
        if(CMAKE_CXX_COMPILER)
            list(APPEND _ws_cfg_args "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}")
        endif()
        if(NOT GENERATOR_IS_MULTI_CONFIG)
            list(APPEND _ws_cfg_args "-DCMAKE_BUILD_TYPE=${_wstui_ws_build_type}")
        endif()
        if(CMAKE_PREFIX_PATH)
            list(APPEND _ws_cfg_args "-DCMAKE_PREFIX_PATH=${CMAKE_PREFIX_PATH}")
        endif()
        if(Qt6_DIR)
            list(APPEND _ws_cfg_args "-DQt6_DIR=${Qt6_DIR}")
        endif()
        if(CMAKE_OSX_DEPLOYMENT_TARGET)
            list(APPEND _ws_cfg_args "-DCMAKE_OSX_DEPLOYMENT_TARGET=${CMAKE_OSX_DEPLOYMENT_TARGET}")
        endif()
        if(CMAKE_OSX_ARCHITECTURES)
            list(APPEND _ws_cfg_args "-DCMAKE_OSX_ARCHITECTURES=${CMAKE_OSX_ARCHITECTURES}")
        endif()
        if(APPLE)
            list(APPEND _ws_cfg_args "-DENABLE_APPLICATION_BUNDLE=OFF")
        endif()

        list(APPEND _ws_cfg_args
            "-DENABLE_WERROR=${ENABLE_WERROR}"
            -DBUILD_wireshark=OFF
            -DBUILD_stratoshark=OFF
            "-DBUILD_tshark=${WSTUI_BUILD_TSHARK}"
            -DBUILD_dumpcap=ON
            -DBUILD_rawshark=OFF
            -DBUILD_sharkd=OFF
            -DBUILD_editcap=OFF
            -DBUILD_capinfos=OFF
            -DBUILD_captype=OFF
            -DBUILD_mergecap=OFF
            -DBUILD_reordercap=OFF
            -DBUILD_text2pcap=OFF
            -DBUILD_dftest=OFF
            -DBUILD_randpkt=OFF
            -DBUILD_androiddump=OFF
            -DBUILD_sshdump=OFF
            -DBUILD_ciscodump=OFF
            -DBUILD_dpauxmon=OFF
            -DBUILD_randpktdump=OFF
            -DBUILD_sdjournal=OFF
            -DBUILD_udpdump=OFF
            -DBUILD_wifidump=OFF
            -DBUILD_etwdump=OFF
        )
    endif()

    if(WIRESHARK_CMAKE_ARGS)
        list(APPEND _ws_cfg_args ${WIRESHARK_CMAKE_ARGS})
    endif()

    execute_process(
        COMMAND "${CMAKE_COMMAND}" ${_ws_cfg_args}
        RESULT_VARIABLE _ws_cfg_rc
    )
    if(NOT _ws_cfg_rc EQUAL 0)
        message(FATAL_ERROR
            "Failed to configure Wireshark sub-build (${_wstui_ws_src} -> ${_wstui_ws_build}).")
    endif()

    if(NOT _wstui_ws_is_external_existing)
        file(WRITE "${_wstui_ws_managed_marker}" "Managed by wireshark-tui CMake build\n")
    endif()
    file(WRITE "${_wstui_ws_sig_file}" "${_wstui_expected_sig}")
    if(WSTUI_RECONFIGURE_WIRESHARK)
        set(WSTUI_RECONFIGURE_WIRESHARK OFF CACHE BOOL
            "Force re-configuring the Wireshark sub-build on the next CMake configure" FORCE)
    endif()
else()
    message(STATUS "Using cached Wireshark sub-build: ${_wstui_ws_build}")
endif()

if(NOT EXISTS "${_wstui_ws_bridge_file}")
    message(FATAL_ERROR
        "Expected Wireshark bridge file was not generated: ${_wstui_ws_bridge_file}")
endif()

include("${_wstui_ws_bridge_file}")

set(WSTUI_WIRESHARK_SOURCE_DIR "${WSTUI_WS_SOURCE_DIR}")
set(WSTUI_WIRESHARK_BINARY_DIR "${WSTUI_WS_BINARY_DIR}")
if(ENABLE_WERROR)
    set(WERROR_COMMON_FLAGS "${WSTUI_WS_WERROR_FLAGS}")
else()
    set(WERROR_COMMON_FLAGS "")
endif()

# 3. Build & stage Wireshark dependencies on demand
if(GENERATOR_IS_MULTI_CONFIG)
    set(_wstui_stage_run_dir "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/$<CONFIG>")
else()
    set(_wstui_stage_run_dir "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
endif()

set(_wstui_stage_cmd
    COMMAND "${CMAKE_COMMAND}"
        "-DDEST_RUN_DIR=${_wstui_stage_run_dir}"
        "-DWS_RUNTIME_DIR=${WSTUI_WS_RUNTIME_DIR}"
        "-DWS_DATA_DIR=${WSTUI_WS_DATA_DIR}"
        "-DWS_DUMPCAP_FILE=${WSTUI_WS_DUMPCAP_FILE}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/stage-wireshark-runtime.cmake"
)

# Declare Wireshark library outputs so Ninja knows how to produce them before
# linking wstui. For external pre-built Wireshark trees, only declare files that
# do not yet exist so `ninja clean` in wireshark-tui never removes external libs.
set(_wstui_ws_declared_outputs)
foreach(_bp IN LISTS WSTUI_WS_BYPRODUCTS)
    if(_wstui_ws_build_is_internal OR GENERATOR_IS_MULTI_CONFIG OR NOT EXISTS "${_bp}")
        list(APPEND _wstui_ws_declared_outputs "${_bp}")
    endif()
endforeach()

set(_wstui_ws_build_config_args)
if(GENERATOR_IS_MULTI_CONFIG)
    set(_wstui_ws_build_config_args --config "$<CONFIG>")
endif()

if(WSTUI_ALWAYS_BUILD_WIRESHARK)
    add_custom_target(wstui_wireshark_deps
        COMMAND "${CMAKE_COMMAND}" --build "${_wstui_ws_build}"
            ${_wstui_ws_build_config_args}
            --target ${WSTUI_WS_BUILD_TARGETS}
        ${_wstui_stage_cmd}
        BYPRODUCTS ${_wstui_ws_declared_outputs}
        COMMENT "Building Wireshark dependencies (${WSTUI_WS_BUILD_TARGETS})"
        USES_TERMINAL
    )
else()
    if(GENERATOR_IS_MULTI_CONFIG)
        set(_wstui_ws_built_stamp "${CMAKE_BINARY_DIR}/.wstui_ws_deps_$<CONFIG>.stamp")
    else()
        set(_wstui_ws_built_stamp "${CMAKE_BINARY_DIR}/.wstui_ws_deps.stamp")
    endif()
    add_custom_command(
        OUTPUT "${_wstui_ws_built_stamp}" ${_wstui_ws_declared_outputs}
        COMMAND "${CMAKE_COMMAND}" --build "${_wstui_ws_build}"
            ${_wstui_ws_build_config_args}
            --target ${WSTUI_WS_BUILD_TARGETS}
        ${_wstui_stage_cmd}
        COMMAND "${CMAKE_COMMAND}" -E touch "${_wstui_ws_built_stamp}"
        DEPENDS "${_wstui_ws_bridge_file}"
        COMMENT "Building Wireshark dependencies (${WSTUI_WS_BUILD_TARGETS})"
        USES_TERMINAL
    )
    add_custom_target(wstui_wireshark_deps
        DEPENDS "${_wstui_ws_built_stamp}"
    )
endif()

# Explicit target for developers actively editing Wireshark alongside wstui.
add_custom_target(wstui_wireshark_rebuild
    COMMAND "${CMAKE_COMMAND}" --build "${_wstui_ws_build}"
        ${_wstui_ws_build_config_args}
        --target ${WSTUI_WS_BUILD_TARGETS}
    ${_wstui_stage_cmd}
    COMMENT "Rebuilding Wireshark dependencies (${WSTUI_WS_BUILD_TARGETS})"
    USES_TERMINAL
)

# SPDX-License-Identifier: GPL-2.0-or-later
#
# Zero-mutation Wireshark CMake export hook used by `cmake/wireshark-deps.cmake`.
#
# Passed as `-DCMAKE_PROJECT_INCLUDE=<ptyshark>/cmake/wireshark-export.cmake`
# when configuring Wireshark into a sub-build directory. After Wireshark defines
# all of its targets, this hook:
#   1. Ensures `qtcore_models` is built (without QtGui/QtWidgets). If the
#      Wireshark tree already ships `ui/qt/models/CMakeLists.txt` (MR !28864),
#      uses it natively; otherwise copies only the 8 model files into a
#      build-directory overlay, applies `patches/wireshark-qtcore-models.patch`
#      there without mutating the Wireshark source tree, and defines
#      `qtcore_models`.
#   2. Aggregates Wireshark's internal OBJECT targets and core C/C++ helpers
#      into a static `ptyshark_ws_bridge` archive inside Wireshark's build.
#   3. Emits `${CMAKE_BINARY_DIR}/WiresharkTuiBridge.cmake` exporting an
#      IMPORTED `Wireshark::TuiBridge` target plus runtime paths for `dumpcap`,
#      `tshark`, and Wireshark data files so `ptyshark/CMakeLists.txt` can
#      be opened directly as a top-level project in Qt Creator, VS Code, CLion,
#      and other IDEs.

# CMAKE_PROJECT_INCLUDE runs for every project() call; only attach to Wireshark's
# top-level project.
if(NOT CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    return()
endif()

set(_PTYSHARK_EXPORT_DIR "${CMAKE_CURRENT_LIST_DIR}")
get_filename_component(_PTYSHARK_DEFAULT_PATCH_FILE
    "${_PTYSHARK_EXPORT_DIR}/../patches/wireshark-qtcore-models.patch" ABSOLUTE)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core)

# Mirror Wireshark's /usr/local/opt/gettext check for Apple Silicon Homebrew.
if(APPLE AND EXISTS /opt/homebrew/opt/gettext/include)
    include_directories(SYSTEM /opt/homebrew/opt/gettext/include)
    link_directories(/opt/homebrew/opt/gettext/lib)
endif()

set_property(GLOBAL PROPERTY _PTYSHARK_EXPORT_ATTACHED FALSE)

# Unwrap simple CMake generator expressions used in Wireshark's link/include lists.
function(_ptyshark_unwrap_genex raw_item out_var)
    set(_item "${raw_item}")
    string(STRIP "${_item}" _item)

    # Strip $<LINK_ONLY:...>
    if(_item MATCHES "^\\$<LINK_ONLY:(.+)>$")
        set(_item "${CMAKE_MATCH_1}")
    endif()

    # Evaluate $<$<BOOL:cond>:value>
    if(_item MATCHES "^\\$<\\$<BOOL:([^>]*)>:(.+)>$")
        set(_cond "${CMAKE_MATCH_1}")
        set(_val "${CMAKE_MATCH_2}")
        if(_cond)
            set(_item "${_val}")
        else()
            set(_item "")
        endif()
    endif()

    # Evaluate $<TARGET_NAME_IF_EXISTS:tgt>
    if(_item MATCHES "^\\$<TARGET_NAME_IF_EXISTS:([^>]+)>$")
        if(TARGET "${CMAKE_MATCH_1}")
            set(_item "${CMAKE_MATCH_1}")
        else()
            set(_item "")
        endif()
    endif()

    # Unwrap $<BUILD_INTERFACE:...> and drop $<INSTALL_INTERFACE:...>
    if(_item MATCHES "^\\$<BUILD_INTERFACE:(.+)>$")
        set(_item "${CMAKE_MATCH_1}")
    elseif(_item MATCHES "^\\$<INSTALL_INTERFACE:.*>$")
        set(_item "")
    endif()

    set(${out_var} "${_item}" PARENT_SCOPE)
endfunction()

# Recursively collect transitive link items, include dirs, system include dirs,
# and compile definitions from Wireshark targets in topological order (dependents
# before dependencies when reversed).
function(_ptyshark_walk_target tgt)
    get_property(_visited GLOBAL PROPERTY _PTYSHARK_WALK_VISITED)
    if("${tgt}" IN_LIST _visited)
        return()
    endif()
    set_property(GLOBAL APPEND PROPERTY _PTYSHARK_WALK_VISITED "${tgt}")

    if(NOT TARGET "${tgt}")
        return()
    endif()

    # Qt6 targets are provided natively by find_package(Qt6 ...) in ptyshark.
    if("${tgt}" MATCHES "^Qt6::" OR "${tgt}" MATCHES "^Qt::")
        return()
    endif()

    get_target_property(_type "${tgt}" TYPE)
    get_target_property(_imported "${tgt}" IMPORTED)

    # Collect public/interface include directories
    get_target_property(_inc_dirs "${tgt}" INTERFACE_INCLUDE_DIRECTORIES)
    if(_inc_dirs)
        foreach(_raw_inc IN LISTS _inc_dirs)
            _ptyshark_unwrap_genex("${_raw_inc}" _inc)
            if(_inc)
                if(_imported)
                    set_property(GLOBAL APPEND PROPERTY _PTYSHARK_WALK_SYS_INCLUDES "${_inc}")
                else()
                    set_property(GLOBAL APPEND PROPERTY _PTYSHARK_WALK_INCLUDES "${_inc}")
                endif()
            endif()
        endforeach()
    endif()

    get_target_property(_sys_inc_dirs "${tgt}" INTERFACE_SYSTEM_INCLUDE_DIRECTORIES)
    if(_sys_inc_dirs)
        foreach(_raw_inc IN LISTS _sys_inc_dirs)
            _ptyshark_unwrap_genex("${_raw_inc}" _inc)
            if(_inc)
                set_property(GLOBAL APPEND PROPERTY _PTYSHARK_WALK_SYS_INCLUDES "${_inc}")
            endif()
        endforeach()
    endif()

    # Collect public/interface compile definitions
    get_target_property(_defs "${tgt}" INTERFACE_COMPILE_DEFINITIONS)
    if(_defs)
        foreach(_raw_def IN LISTS _defs)
            _ptyshark_unwrap_genex("${_raw_def}" _def)
            if(_def)
                set_property(GLOBAL APPEND PROPERTY _PTYSHARK_WALK_DEFS "${_def}")
            endif()
        endforeach()
    endif()

    # Collect link dependencies:
    # - Non-imported STATIC/OBJECT libraries propagate private LINK_LIBRARIES too.
    # - SHARED and IMPORTED targets propagate INTERFACE_LINK_LIBRARIES only.
    set(_raw_links)
    get_target_property(_iface_links "${tgt}" INTERFACE_LINK_LIBRARIES)
    if(_iface_links)
        list(APPEND _raw_links ${_iface_links})
    endif()
    if(NOT _imported AND (_type STREQUAL "STATIC_LIBRARY" OR _type STREQUAL "OBJECT_LIBRARY"))
        get_target_property(_priv_links "${tgt}" LINK_LIBRARIES)
        if(_priv_links)
            list(APPEND _raw_links ${_priv_links})
        endif()
    endif()

    # Iterate in reverse so that reversing post-order once at the end preserves
    # the exact original order of non-target library lists (e.g. libnl-genl-3
    # before libnl-3, or -framework CoreFoundation pairs on macOS).
    if(_raw_links)
        list(REVERSE _raw_links)
    endif()
    foreach(_raw_link IN LISTS _raw_links)
        _ptyshark_unwrap_genex("${_raw_link}" _link)
        if(NOT _link)
            continue()
        endif()
        if(TARGET "${_link}")
            _ptyshark_walk_target("${_link}")
        else()
            set_property(GLOBAL APPEND PROPERTY _PTYSHARK_WALK_LIBS_POSTORDER "${_link}")
        endif()
    endforeach()

    # Emit this target's linker artifact in post-order (reversed at the end so
    # dependents always precede dependencies on the linker command line).
    if(_type STREQUAL "STATIC_LIBRARY" OR _type STREQUAL "SHARED_LIBRARY" OR _type STREQUAL "UNKNOWN_LIBRARY")
        set_property(GLOBAL APPEND PROPERTY _PTYSHARK_WALK_LIBS_POSTORDER "$<TARGET_LINKER_FILE:${tgt}>")
        if(NOT _imported)
            set_property(GLOBAL APPEND PROPERTY _PTYSHARK_WALK_BUILT_BYPRODUCTS "$<TARGET_FILE:${tgt}>")
            if(_type STREQUAL "SHARED_LIBRARY")
                set_property(GLOBAL APPEND PROPERTY _PTYSHARK_WALK_BUILT_BYPRODUCTS "$<TARGET_LINKER_FILE:${tgt}>")
            endif()
        endif()
    endif()
endfunction()

# Build a Qt6::Core-only `qtcore_models` OBJECT target from a vanilla upstream
# Wireshark checkout by copying only the 8 model files into a build-dir overlay
# and applying patches/wireshark-qtcore-models.patch there (never mutating the
# Wireshark source tree).
function(_ptyshark_create_patched_qtcore_models out_overlay_dir)
    if(PTYSHARK_QTCORE_MODELS_PATCH)
        get_filename_component(_patch_file "${PTYSHARK_QTCORE_MODELS_PATCH}" ABSOLUTE)
    else()
        set(_patch_file "${_PTYSHARK_DEFAULT_PATCH_FILE}")
    endif()
    if(NOT EXISTS "${_patch_file}")
        message(FATAL_ERROR
            "Wireshark source at ${CMAKE_SOURCE_DIR} does not ship ui/qt/models/CMakeLists.txt "
            "and the qtcore_models overlay patch was not found at: ${_patch_file}")
    endif()

    set(_patched_rel_files
        ui/qt/models/packet_list_model.h
        ui/qt/models/packet_list_model.cpp
        ui/qt/models/packet_list_proxy_model.h
        ui/qt/models/packet_list_proxy_model.cpp
        ui/qt/models/proto_tree_model.h
        ui/qt/models/proto_tree_model.cpp
        ui/qt/utils/field_information.h
        ui/qt/utils/field_information.cpp
    )
    set(_overlay_support_headers
        ui/qt/models/packet_list_record.h
        ui/qt/utils/idata_printable.h
    )
    set(_unpatched_rel_files
        ui/qt/models/packet_list_record.h
        ui/qt/models/packet_list_record.cpp
        ui/qt/utils/idata_printable.h
        ui/qt/utils/proto_node.h
        ui/qt/utils/proto_node.cpp
    )

    foreach(_rel IN LISTS _patched_rel_files _unpatched_rel_files)
        if(NOT EXISTS "${CMAKE_SOURCE_DIR}/${_rel}")
            message(FATAL_ERROR
                "Wireshark source at ${CMAKE_SOURCE_DIR} is missing required file '${_rel}'. "
                "ptyshark requires Wireshark >= 4.7 (post-0b9f92bfa2 with PacketListProxyModel and epan/cfile.h).")
        endif()
    endforeach()

    find_package(Git REQUIRED)

    set(_overlay_dir "${CMAKE_BINARY_DIR}/ptyshark_overlay")
    file(REMOVE_RECURSE "${_overlay_dir}")
    file(MAKE_DIRECTORY
        "${_overlay_dir}/ui/qt/models"
        "${_overlay_dir}/ui/qt/utils"
    )
    foreach(_rel IN LISTS _patched_rel_files _overlay_support_headers)
        file(COPY_FILE "${CMAKE_SOURCE_DIR}/${_rel}" "${_overlay_dir}/${_rel}")
    endforeach()

    # Initialize a throwaway git dir inside the build-dir overlay so `git apply`
    # never walks up into a parent repository (e.g. when build/ sits inside
    # the ptyshark repo), then remove .git immediately after applying.
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" init -q "${_overlay_dir}"
        RESULT_VARIABLE _git_init_rc
        OUTPUT_VARIABLE _git_init_out
        ERROR_VARIABLE _git_init_err
    )
    if(NOT _git_init_rc EQUAL 0)
        message(FATAL_ERROR
            "Failed to initialize temporary overlay for qtcore_models patch: ${_git_init_err}")
    endif()

    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${_overlay_dir}" apply --whitespace=nowarn "${_patch_file}"
        RESULT_VARIABLE _apply_rc
        OUTPUT_VARIABLE _apply_out
        ERROR_VARIABLE _apply_err
    )
    file(REMOVE_RECURSE "${_overlay_dir}/.git")

    if(NOT _apply_rc EQUAL 0)
        message(FATAL_ERROR
            "Failed to apply qtcore_models decoupling patch (${_patch_file}) against Wireshark "
            "source at ${CMAKE_SOURCE_DIR}.\n"
            "The selected Wireshark ref may be older than 4.7 (pre-0b9f92bfa2) or upstream model "
            "files may have drifted.\n"
            "--- git apply diagnostics ---\n${_apply_err}${_apply_out}")
    endif()

    message(STATUS
        "Applied qtcore_models decoupling overlay patch into ${_overlay_dir} (Wireshark source untouched)")

    set(_qtcore_headers
        "${_overlay_dir}/ui/qt/models/packet_list_model.h"
        "${_overlay_dir}/ui/qt/models/packet_list_proxy_model.h"
        "${CMAKE_SOURCE_DIR}/ui/qt/models/packet_list_record.h"
        "${_overlay_dir}/ui/qt/models/proto_tree_model.h"
        "${_overlay_dir}/ui/qt/utils/field_information.h"
        "${CMAKE_SOURCE_DIR}/ui/qt/utils/proto_node.h"
    )
    set(_qtcore_srcs
        "${_overlay_dir}/ui/qt/models/packet_list_model.cpp"
        "${_overlay_dir}/ui/qt/models/packet_list_proxy_model.cpp"
        "${CMAKE_SOURCE_DIR}/ui/qt/models/packet_list_record.cpp"
        "${_overlay_dir}/ui/qt/models/proto_tree_model.cpp"
        "${_overlay_dir}/ui/qt/utils/field_information.cpp"
        "${CMAKE_SOURCE_DIR}/ui/qt/utils/proto_node.cpp"
    )

    set_source_files_properties(
        ${_qtcore_srcs}
        PROPERTIES
        COMPILE_FLAGS "${WERROR_COMMON_FLAGS}"
    )

    add_library(qtcore_models OBJECT
        ${_qtcore_headers}
        ${_qtcore_srcs}
    )
    target_include_directories(qtcore_models
        BEFORE
        PRIVATE
            "${_overlay_dir}"
            "${_overlay_dir}/ui/qt"
            "${CMAKE_SOURCE_DIR}"
            "${CMAKE_BINARY_DIR}"
            "${CMAKE_SOURCE_DIR}/ui/qt"
    )
    target_link_libraries(qtcore_models
        PUBLIC
            Qt6::Core
        PRIVATE
            ui
            wiretap
            epan
            wsutil
    )
    set_target_properties(qtcore_models PROPERTIES
        AUTOMOC ON
        AUTOUIC OFF
        AUTORCC OFF
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        POSITION_INDEPENDENT_CODE ON
    )
    if(MSVC)
        if(Qt6Core_VERSION VERSION_LESS "6.5.4")
            target_compile_definitions(qtcore_models PUBLIC _SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING)
        endif()
    endif()

    set(${out_overlay_dir} "${_overlay_dir}" PARENT_SCOPE)
endfunction()

function(_ptyshark_export_on_cpack _var _access _value _list_file _stack)
    if(NOT _access STREQUAL "MODIFIED_ACCESS")
        return()
    endif()
    get_property(_attached GLOBAL PROPERTY _PTYSHARK_EXPORT_ATTACHED)
    if(_attached)
        return()
    endif()
    set_property(GLOBAL PROPERTY _PTYSHARK_EXPORT_ATTACHED TRUE)

    # Upstream wsutil/CMakeLists.txt links GCrypt::GCrypt to wsutil (not
    # wsutil-objs), which misses <gcrypt.h> on Apple Silicon Homebrew.
    if(TARGET wsutil-objs AND TARGET GCrypt::GCrypt)
        target_link_libraries(wsutil-objs PRIVATE GCrypt::GCrypt)
    endif()

    # In headless builds (-DBUILD_wireshark=OFF -DBUILD_stratoshark=OFF),
    # Wireshark's top-level CMakeLists.txt skips ui/qt/models. Use Wireshark's
    # native ui/qt/models/CMakeLists.txt when present (MR !28864 merged or
    # fork branch), otherwise build `qtcore_models` from a patched build-dir
    # overlay against vanilla upstream Wireshark.
    set(_ptyshark_overlay_dir "")
    if(NOT TARGET qtcore_models)
        if(EXISTS "${CMAKE_SOURCE_DIR}/ui/qt/models/CMakeLists.txt")
            add_subdirectory(
                "${CMAKE_SOURCE_DIR}/ui/qt/models"
                "${CMAKE_BINARY_DIR}/ui/qt/models"
            )
        else()
            _ptyshark_create_patched_qtcore_models(_ptyshark_overlay_dir)
        endif()
    endif()

    set(_bridge_c_srcs
        "${CMAKE_SOURCE_DIR}/file.c"
        "${CMAKE_SOURCE_DIR}/fileset.c"
        "${CMAKE_SOURCE_DIR}/app/wireshark_flavor.c"
    )
    set(_bridge_cxx_srcs)
    set(_bridge_headers)

    get_target_property(_qtcore_models_srcs qtcore_models SOURCES)
    if(NOT _qtcore_models_srcs MATCHES "interface_statistics\\.cpp")
        list(APPEND _bridge_cxx_srcs
            "${CMAKE_SOURCE_DIR}/ui/qt/manager/interface_statistics.cpp"
            "${CMAKE_SOURCE_DIR}/ui/qt/manager/interface_stats_worker.cpp"
        )
        list(APPEND _bridge_headers
            "${CMAKE_SOURCE_DIR}/ui/qt/manager/interface_statistics.h"
            "${CMAKE_SOURCE_DIR}/ui/qt/manager/interface_stats_worker.h"
        )
    endif()

    set(_bridge_needs_glib_moc FALSE)
    if(NOT _qtcore_models_srcs MATCHES "glib_mainloop_on_qeventloop\\.cpp")
        list(APPEND _bridge_cxx_srcs
            "${CMAKE_SOURCE_DIR}/ui/qt/glib_mainloop_on_qeventloop.cpp"
        )
        set_source_files_properties(
            "${CMAKE_SOURCE_DIR}/ui/qt/glib_mainloop_on_qeventloop.cpp"
            "${CMAKE_SOURCE_DIR}/ui/qt/glib_mainloop_on_qeventloop.h"
            PROPERTIES SKIP_AUTOMOC ON
        )
        set(_bridge_needs_glib_moc TRUE)
    endif()

    set_source_files_properties(
        ${_bridge_c_srcs}
        ${_bridge_cxx_srcs}
        PROPERTIES
        COMPILE_FLAGS "${WERROR_COMMON_FLAGS}"
    )

    add_library(ptyshark_ws_bridge STATIC
        $<TARGET_OBJECTS:extcap_support>
        $<TARGET_OBJECTS:qtcore_models>
        ${_bridge_c_srcs}
        ${_bridge_cxx_srcs}
        ${_bridge_headers}
    )
    set_target_properties(ptyshark_ws_bridge PROPERTIES
        AUTOMOC ON
        AUTOUIC OFF
        AUTORCC OFF
        CXX_STANDARD 17
        CXX_STANDARD_REQUIRED ON
        POSITION_INDEPENDENT_CODE ON
    )
    set(_bridge_public_includes)
    if(_ptyshark_overlay_dir)
        list(APPEND _bridge_public_includes
            "${_ptyshark_overlay_dir}"
            "${_ptyshark_overlay_dir}/ui/qt"
        )
    endif()
    list(APPEND _bridge_public_includes
        "${CMAKE_SOURCE_DIR}"
        "${CMAKE_SOURCE_DIR}/include"
        "${CMAKE_BINARY_DIR}"
        "${CMAKE_SOURCE_DIR}/ui/qt"
    )
    target_include_directories(ptyshark_ws_bridge
        PUBLIC
            ${_bridge_public_includes}
    )
    target_link_libraries(ptyshark_ws_bridge
        PUBLIC
            Qt6::Core
            ui
            capchild
            caputils
            iface_monitor
            wiretap
            epan
            wsutil
            ${APPLE_CORE_FOUNDATION_LIBRARY}
            ${APPLE_SYSTEM_CONFIGURATION_LIBRARY}
            ${SOCKET_LIBRARY}
    )
    if(_bridge_needs_glib_moc)
        qt_wrap_cpp(_bridge_glib_moc
            "${CMAKE_SOURCE_DIR}/ui/qt/glib_mainloop_on_qeventloop.h"
            TARGET ptyshark_ws_bridge
            OPTIONS -b glib.h
        )
        target_sources(ptyshark_ws_bridge PRIVATE ${_bridge_glib_moc})
    endif()

    # Keep dumpcap relocatable alongside libwsutil on Linux.
    if(UNIX AND NOT APPLE AND TARGET dumpcap)
        target_link_options(dumpcap PRIVATE
            "-Wl,--disable-new-dtags"
            "-Wl,-rpath,$ORIGIN:$ORIGIN/../lib"
        )
    endif()

    # Generate Wireshark's Win32 .rc manifest for ptyshark when targeting Windows.
    set(_ptyshark_win32_rc "")
    if(WIN32 AND COMMAND set_executable_resources)
        set(ptyshark_FILES)
        set_executable_resources(ptyshark "ptyshark")
        if(ptyshark_FILES)
            list(GET ptyshark_FILES 0 _ptyshark_win32_rc)
        endif()
    endif()

    # Walk transitive dependencies of ptyshark_ws_bridge.
    set_property(GLOBAL PROPERTY _PTYSHARK_WALK_VISITED "")
    set_property(GLOBAL PROPERTY _PTYSHARK_WALK_INCLUDES "")
    set_property(GLOBAL PROPERTY _PTYSHARK_WALK_SYS_INCLUDES "")
    set_property(GLOBAL PROPERTY _PTYSHARK_WALK_DEFS "")
    set_property(GLOBAL PROPERTY _PTYSHARK_WALK_LIBS_POSTORDER "")
    set_property(GLOBAL PROPERTY _PTYSHARK_WALK_BUILT_BYPRODUCTS "")

    _ptyshark_walk_target(ptyshark_ws_bridge)

    get_property(_walk_includes GLOBAL PROPERTY _PTYSHARK_WALK_INCLUDES)
    get_property(_walk_sys_includes GLOBAL PROPERTY _PTYSHARK_WALK_SYS_INCLUDES)
    get_property(_walk_defs GLOBAL PROPERTY _PTYSHARK_WALK_DEFS)
    get_property(_walk_libs_post GLOBAL PROPERTY _PTYSHARK_WALK_LIBS_POSTORDER)
    get_property(_walk_byproducts GLOBAL PROPERTY _PTYSHARK_WALK_BUILT_BYPRODUCTS)

    # Also propagate Wireshark's top-level directory compile definitions (e.g.
    # G_DISABLE_DEPRECATED, G_DISABLE_SINGLE_INCLUDES, CARES_NO_DEPRECATED).
    get_directory_property(_ws_dir_defs DIRECTORY "${CMAKE_SOURCE_DIR}" COMPILE_DEFINITIONS)
    if(_ws_dir_defs)
        list(APPEND _walk_defs ${_ws_dir_defs})
    endif()

    # Reverse post-order -> topological order (dependents before dependencies).
    # Deduplicate in post-order first so shared deps sink to their latest
    # required position after reversing once; preserve non-library option flags
    # (e.g. repeated -framework pairs on macOS).
    set(_walk_libs)
    if(_walk_libs_post)
        set(_seen_libs)
        foreach(_lib IN LISTS _walk_libs_post)
            if(_lib MATCHES "^-" AND NOT _lib MATCHES "^-l")
                list(APPEND _walk_libs "${_lib}")
            elseif(NOT "${_lib}" IN_LIST _seen_libs)
                list(APPEND _seen_libs "${_lib}")
                list(APPEND _walk_libs "${_lib}")
            endif()
        endforeach()
        list(REVERSE _walk_libs)
    endif()

    # Strip compiler implicit system include dirs (such as /usr/include) so
    # -isystem /usr/include never breaks libstdc++'s #include_next search order.
    set(_implicit_incs ${CMAKE_C_IMPLICIT_INCLUDE_DIRECTORIES} ${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES})
    if(_walk_includes)
        list(REMOVE_DUPLICATES _walk_includes)
        if(_implicit_incs)
            list(REMOVE_ITEM _walk_includes ${_implicit_incs})
        endif()
    endif()
    if(_walk_sys_includes)
        list(REMOVE_DUPLICATES _walk_sys_includes)
        if(_implicit_incs)
            list(REMOVE_ITEM _walk_sys_includes ${_implicit_incs})
        endif()
    endif()
    if(_walk_defs)
        list(REMOVE_DUPLICATES _walk_defs)
    endif()

    set(_ws_build_targets ptyshark_ws_bridge)
    set(_ws_dumpcap_file "")
    if(TARGET dumpcap)
        list(APPEND _ws_build_targets dumpcap)
        set(_ws_dumpcap_file "$<TARGET_FILE:dumpcap>")
        list(APPEND _walk_byproducts "$<TARGET_FILE:dumpcap>")
    endif()
    set(_ws_tshark_file "")
    if(TARGET tshark)
        list(APPEND _ws_build_targets tshark)
        set(_ws_tshark_file "$<TARGET_FILE:tshark>")
        list(APPEND _walk_byproducts "$<TARGET_FILE:tshark>")
    endif()
    if(TARGET copy_data_files)
        list(APPEND _ws_build_targets copy_data_files)
    endif()
    if(_walk_byproducts)
        list(REMOVE_DUPLICATES _walk_byproducts)
    endif()

    # Resolve Wireshark's runtime data directory matching Wireshark's layout.
    if(WIRESHARK_DATAFILE_DIR)
        set(_ws_data_dir "${WIRESHARK_DATAFILE_DIR}")
    elseif(ENABLE_APPLICATION_BUNDLE)
        if(GENERATOR_IS_MULTI_CONFIG)
            set(_ws_data_dir "${CMAKE_BINARY_DIR}/run/$<CONFIG>/Wireshark.app/Contents/Resources/share/wireshark")
        else()
            set(_ws_data_dir "${CMAKE_BINARY_DIR}/run/Wireshark.app/Contents/Resources/share/wireshark")
        endif()
    else()
        if(GENERATOR_IS_MULTI_CONFIG)
            set(_ws_data_dir "${CMAKE_BINARY_DIR}/run/$<CONFIG>/share/wireshark")
        else()
            set(_ws_data_dir "${CMAKE_BINARY_DIR}/run/share/wireshark")
        endif()
    endif()

    # Format list contents safely as quoted CMake arguments.
    function(_ptyshark_format_cmake_list in_list out_var)
        set(_lines "")
        foreach(_el IN LISTS in_list)
            string(REPLACE "\\" "\\\\" _esc "${_el}")
            string(REPLACE "\"" "\\\"" _esc "${_esc}")
            string(APPEND _lines "    \"${_esc}\"\n")
        endforeach()
        set(${out_var} "${_lines}" PARENT_SCOPE)
    endfunction()

    _ptyshark_format_cmake_list("${_walk_libs}" _fmt_libs)
    _ptyshark_format_cmake_list("${_walk_includes}" _fmt_includes)
    _ptyshark_format_cmake_list("${_walk_sys_includes}" _fmt_sys_includes)
    _ptyshark_format_cmake_list("${_walk_defs}" _fmt_defs)
    _ptyshark_format_cmake_list("${_walk_byproducts}" _fmt_byproducts)
    _ptyshark_format_cmake_list("${_ws_build_targets}" _fmt_targets)

    set(_bridge_body
"# Auto-generated by ptyshark/cmake/wireshark-export.cmake — do not edit.
set(PTYSHARK_WS_SOURCE_DIR \"${CMAKE_SOURCE_DIR}\")
set(PTYSHARK_WS_BINARY_DIR \"${CMAKE_BINARY_DIR}\")
set(PTYSHARK_WS_RUNTIME_DIR \"$<TARGET_FILE_DIR:epan>\")
set(PTYSHARK_WS_DATA_DIR \"${_ws_data_dir}\")
set(PTYSHARK_WS_DUMPCAP_FILE \"${_ws_dumpcap_file}\")
set(PTYSHARK_WS_TSHARK_FILE \"${_ws_tshark_file}\")
set(PTYSHARK_WS_WERROR_FLAGS \"${WERROR_COMMON_FLAGS}\")
set(PTYSHARK_WS_WIN32_RC_FILE \"${_ptyshark_win32_rc}\")
set(PTYSHARK_WS_BUILD_TARGETS
${_fmt_targets})
set(PTYSHARK_WS_BYPRODUCTS
${_fmt_byproducts})
set(PTYSHARK_WS_LINK_LIBRARIES
${_fmt_libs})
set(PTYSHARK_WS_INCLUDE_DIRECTORIES
${_fmt_includes})
set(PTYSHARK_WS_SYSTEM_INCLUDE_DIRECTORIES
${_fmt_sys_includes})
set(PTYSHARK_WS_COMPILE_DEFINITIONS
${_fmt_defs})
list(FILTER PTYSHARK_WS_COMPILE_DEFINITIONS EXCLUDE REGEX \"^$\")
list(FILTER PTYSHARK_WS_BYPRODUCTS EXCLUDE REGEX \"^$\")
if(PTYSHARK_WS_BYPRODUCTS)
    list(REMOVE_DUPLICATES PTYSHARK_WS_BYPRODUCTS)
endif()
"
    )

    if(GENERATOR_IS_MULTI_CONFIG)
        file(GENERATE
            OUTPUT "${CMAKE_BINARY_DIR}/WiresharkTuiBridge-$<CONFIG>.cmake"
            CONTENT "${_bridge_body}"
        )
        set(_master_content "# Auto-generated multi-config wrapper by wireshark-export.cmake\n")
        string(APPEND _master_content "set(PTYSHARK_WS_MULTI_CONFIG TRUE)\n")
        string(APPEND _master_content "set(PTYSHARK_WS_CONFIGS \"${CMAKE_CONFIGURATION_TYPES}\")\n")
        string(APPEND _master_content "if(NOT TARGET Wireshark::TuiBridge)\n")
        string(APPEND _master_content "    add_library(Wireshark::TuiBridge INTERFACE IMPORTED)\n")
        string(APPEND _master_content "endif()\n")
        string(APPEND _master_content "set(_ptyshark_mc_byproducts)\n")
        string(APPEND _master_content "set(_ptyshark_mc_runtime_dir \"\")\n")
        string(APPEND _master_content "set(_ptyshark_mc_data_dir \"\")\n")
        string(APPEND _master_content "set(_ptyshark_mc_dumpcap_file \"\")\n")
        string(APPEND _master_content "set(_ptyshark_mc_tshark_file \"\")\n")
        foreach(_cfg IN LISTS CMAKE_CONFIGURATION_TYPES)
            string(APPEND _master_content
"include(\"\${CMAKE_CURRENT_LIST_DIR}/WiresharkTuiBridge-${_cfg}.cmake\")
set(PTYSHARK_WS_RUNTIME_DIR_${_cfg} \"\${PTYSHARK_WS_RUNTIME_DIR}\")
set(PTYSHARK_WS_DATA_DIR_${_cfg} \"\${PTYSHARK_WS_DATA_DIR}\")
set(PTYSHARK_WS_DUMPCAP_FILE_${_cfg} \"\${PTYSHARK_WS_DUMPCAP_FILE}\")
set(PTYSHARK_WS_TSHARK_FILE_${_cfg} \"\${PTYSHARK_WS_TSHARK_FILE}\")
string(APPEND _ptyshark_mc_runtime_dir \"\$<\$<CONFIG:${_cfg}>:\${PTYSHARK_WS_RUNTIME_DIR_${_cfg}}>\")
string(APPEND _ptyshark_mc_data_dir \"\$<\$<CONFIG:${_cfg}>:\${PTYSHARK_WS_DATA_DIR_${_cfg}}>\")
if(PTYSHARK_WS_DUMPCAP_FILE_${_cfg})
    string(APPEND _ptyshark_mc_dumpcap_file \"\$<\$<CONFIG:${_cfg}>:\${PTYSHARK_WS_DUMPCAP_FILE_${_cfg}}>\")
endif()
if(PTYSHARK_WS_TSHARK_FILE_${_cfg})
    string(APPEND _ptyshark_mc_tshark_file \"\$<\$<CONFIG:${_cfg}>:\${PTYSHARK_WS_TSHARK_FILE_${_cfg}}>\")
endif()
foreach(_bp IN LISTS PTYSHARK_WS_BYPRODUCTS)
    list(APPEND _ptyshark_mc_byproducts \"\$<\$<CONFIG:${_cfg}>:\${_bp}>\")
endforeach()
foreach(_item IN LISTS PTYSHARK_WS_LINK_LIBRARIES)
    target_link_libraries(Wireshark::TuiBridge INTERFACE \"\$<\$<CONFIG:${_cfg}>:\${_item}>\")
endforeach()
foreach(_item IN LISTS PTYSHARK_WS_INCLUDE_DIRECTORIES)
    target_include_directories(Wireshark::TuiBridge INTERFACE \"\$<\$<CONFIG:${_cfg}>:\${_item}>\")
endforeach()
foreach(_item IN LISTS PTYSHARK_WS_SYSTEM_INCLUDE_DIRECTORIES)
    target_include_directories(Wireshark::TuiBridge SYSTEM INTERFACE \"\$<\$<CONFIG:${_cfg}>:\${_item}>\")
endforeach()
foreach(_item IN LISTS PTYSHARK_WS_COMPILE_DEFINITIONS)
    target_compile_definitions(Wireshark::TuiBridge INTERFACE \"\$<\$<CONFIG:${_cfg}>:\${_item}>\")
endforeach()
"
            )
        endforeach()
        string(APPEND _master_content
"set(PTYSHARK_WS_BYPRODUCTS \${_ptyshark_mc_byproducts})
set(PTYSHARK_WS_RUNTIME_DIR \"\${_ptyshark_mc_runtime_dir}\")
set(PTYSHARK_WS_DATA_DIR \"\${_ptyshark_mc_data_dir}\")
set(PTYSHARK_WS_DUMPCAP_FILE \"\${_ptyshark_mc_dumpcap_file}\")
set(PTYSHARK_WS_TSHARK_FILE \"\${_ptyshark_mc_tshark_file}\")
"
        )
        file(WRITE "${CMAKE_BINARY_DIR}/WiresharkTuiBridge.cmake" "${_master_content}")
    else()
        file(GENERATE
            OUTPUT "${CMAKE_BINARY_DIR}/WiresharkTuiBridge.cmake"
            CONTENT "${_bridge_body}
if(NOT TARGET Wireshark::TuiBridge)
    add_library(Wireshark::TuiBridge INTERFACE IMPORTED)
    target_link_libraries(Wireshark::TuiBridge INTERFACE \${PTYSHARK_WS_LINK_LIBRARIES})
    target_include_directories(Wireshark::TuiBridge INTERFACE \${PTYSHARK_WS_INCLUDE_DIRECTORIES})
    target_include_directories(Wireshark::TuiBridge SYSTEM INTERFACE \${PTYSHARK_WS_SYSTEM_INCLUDE_DIRECTORIES})
    target_compile_definitions(Wireshark::TuiBridge INTERFACE \${PTYSHARK_WS_COMPILE_DEFINITIONS})
endif()
"
        )
    endif()
endfunction()

variable_watch(CPACK_PACKAGE_NAME _ptyshark_export_on_cpack)

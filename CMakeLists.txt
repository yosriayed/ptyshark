# SPDX-License-Identifier: GPL-2.0-or-later
# Terminal UI frontend for Wireshark (ptyshark). No QtGui or QtWidgets objects are linked.
cmake_minimum_required(VERSION 3.22)

# Default compile_commands.json ON before project() initializes it empty in the cache.
option(CMAKE_EXPORT_COMPILE_COMMANDS
    "Enable/Disable output of compile commands during generation." ON)

project(ptyshark VERSION 0.3.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_SHARED_LIBS "Build shared libraries" ON)

# Place binaries, shared libraries, and QML modules under build/run and build/qml
# (matching Wireshark's flat run/ layout and scripts/package.sh).
# Must precede qt_standard_project_setup().
if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/run")
endif()
if(NOT CMAKE_LIBRARY_OUTPUT_DIRECTORY)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/run")
endif()
if(NOT CMAKE_ARCHIVE_OUTPUT_DIRECTORY)
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/run")
endif()
if(NOT QT_QML_OUTPUT_DIRECTORY)
    set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml" CACHE PATH
        "Output directory for built QML modules")
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Qml)
qt_standard_project_setup(REQUIRES 6.8)
include(GNUInstallDirs)

option(ENABLE_PTYSHARK_TESTS "Enable ptyshark automated tests" ON)
option(PTYSHARK_ENABLE_COVERAGE "Instrument ptyshark targets for Clang source-based code coverage" OFF)
option(PTYSHARK_DEMO_UPDATE_DOCS "Write ptyshark_demo recordings directly into git-tracked doc/assets/" OFF)
option(PTYSHARK_EMBED_BUILD_QML_PATHS "Embed build-tree QML import paths into ptyshark_core (disable for release bundles)" ON)
if(CMAKE_SYSTEM_NAME MATCHES "Linux|Darwin")
    set(_ptyshark_default_ptyview ON)
else()
    set(_ptyshark_default_ptyview OFF)
endif()
option(PTYSHARK_ENABLE_PTYVIEW
    "Enable embedded QmlTui.PtyView terminal pane for --run and --shell (Linux/macOS)"
    ${_ptyshark_default_ptyview})
set(PTYSHARK_VERSION_OVERRIDE "" CACHE STRING
    "Override ptyshark display version (e.g. from a release tag such as v0.3.0)")

function(_ptyshark_load_versions_env versions_file)
    if(NOT EXISTS "${versions_file}")
        return()
    endif()
    file(STRINGS "${versions_file}" _lines)
    foreach(_line IN LISTS _lines)
        string(STRIP "${_line}" _trimmed)
        if(_trimmed MATCHES "^([A-Z0-9_]+)=\"([^\"]*)\"$")
            set("PTYSHARK_DEFAULT_${CMAKE_MATCH_1}" "${CMAKE_MATCH_2}" PARENT_SCOPE)
        endif()
    endforeach()
endfunction()

_ptyshark_load_versions_env("${CMAKE_CURRENT_SOURCE_DIR}/versions.env")

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/wireshark-deps.cmake")

function(_ptyshark_git_shallow_for_ref ref out_var)
    # CMake regex does not support {m,n} quantifiers; check length + hex charset explicitly.
    string(LENGTH "${ref}" _ref_len)
    if(_ref_len GREATER_EQUAL 7 AND _ref_len LESS_EQUAL 40 AND "${ref}" MATCHES "^[0-9a-fA-F]+$")
        set(${out_var} FALSE PARENT_SCOPE)
    else()
        set(${out_var} TRUE PARENT_SCOPE)
    endif()
endfunction()

set(_ptyshark_default_qmltui_url "${PTYSHARK_DEFAULT_QMLTUI_GIT_URL}")
if(NOT _ptyshark_default_qmltui_url)
    set(_ptyshark_default_qmltui_url "https://github.com/qmltui/qmltui.git")
endif()
set(_ptyshark_default_qmltui_ref "${PTYSHARK_DEFAULT_QMLTUI_GIT_REF}")
if(NOT _ptyshark_default_qmltui_ref)
    set(_ptyshark_default_qmltui_ref "main")
endif()
set(_ptyshark_default_dock_url "${PTYSHARK_DEFAULT_QMLTUI_DOCK_GIT_URL}")
if(NOT _ptyshark_default_dock_url)
    set(_ptyshark_default_dock_url "https://github.com/qmltui/dock.git")
endif()
set(_ptyshark_default_dock_ref "${PTYSHARK_DEFAULT_QMLTUI_DOCK_GIT_REF}")
if(NOT _ptyshark_default_dock_ref)
    set(_ptyshark_default_dock_ref "main")
endif()
set(_ptyshark_default_ptyview_url "${PTYSHARK_DEFAULT_QMLTUI_PTYVIEW_GIT_URL}")
if(NOT _ptyshark_default_ptyview_url)
    set(_ptyshark_default_ptyview_url "https://github.com/qmltui/ptyview.git")
endif()
set(_ptyshark_default_ptyview_ref "${PTYSHARK_DEFAULT_QMLTUI_PTYVIEW_GIT_REF}")
if(NOT _ptyshark_default_ptyview_ref)
    set(_ptyshark_default_ptyview_ref "main")
endif()

set(_ptyshark_fc_exclude_args)
if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.28")
    set(_ptyshark_fc_exclude_args EXCLUDE_FROM_ALL)
endif()

set(QMLTUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(QMLTUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(QMLTUI_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(QMLTUI_INSTALL OFF CACHE BOOL "" FORCE)
set(QMLTUI_ENABLE_IMAGE OFF CACHE BOOL "" FORCE)
set(QMLTUI_ENABLE_PRIVATE_QT OFF CACHE BOOL "" FORCE)
set(QMLTUI_ENABLE_RUNNER ${ENABLE_PTYSHARK_TESTS} CACHE BOOL "" FORCE)
set(QMLTUI_GIT_REPOSITORY "${_ptyshark_default_qmltui_url}"
    CACHE STRING "QmlTui git repository URL when fetched via FetchContent")
set(QMLTUI_GIT_TAG "${_ptyshark_default_qmltui_ref}"
    CACHE STRING "QmlTui git branch, tag, or commit when fetched via FetchContent")

if(NOT FETCHCONTENT_SOURCE_DIR_QMLTUI)
    find_package(QmlTui 0.6 CONFIG QUIET)
endif()

if(NOT QmlTui_FOUND AND PTYSHARK_USE_LOCAL_SIBLINGS
   AND NOT QmlTui_DIR AND NOT FETCHCONTENT_SOURCE_DIR_QMLTUI
   AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../qmltui/qmltui/CMakeLists.txt")
    get_filename_component(_ptyshark_sibling_qmltui
        "${CMAKE_CURRENT_SOURCE_DIR}/../qmltui/qmltui" ABSOLUTE)
    set(FETCHCONTENT_SOURCE_DIR_QMLTUI "${_ptyshark_sibling_qmltui}")
endif()

if(QmlTui_FOUND)
    message(STATUS "Found QmlTui ${QmlTui_VERSION}: ${QmlTui_DIR}")
else()
    message(STATUS
        "QmlTui >= 0.6 was not found (set QmlTui_DIR or CMAKE_PREFIX_PATH to use a system install); "
        "using FetchContent (${QMLTUI_GIT_REPOSITORY} @ ${QMLTUI_GIT_TAG})")
    include(FetchContent)
    _ptyshark_git_shallow_for_ref("${QMLTUI_GIT_TAG}" _qmltui_git_shallow)
    FetchContent_Declare(
        qmltui
        GIT_REPOSITORY ${QMLTUI_GIT_REPOSITORY}
        GIT_TAG        ${QMLTUI_GIT_TAG}
        GIT_SHALLOW    ${_qmltui_git_shallow}
        ${_ptyshark_fc_exclude_args}
    )
    FetchContent_MakeAvailable(qmltui)
endif()

set(QMLTUI_DOCK_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(QMLTUI_DOCK_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(QMLTUI_DOCK_INSTALL OFF CACHE BOOL "" FORCE)
set(QMLTUI_DOCK_GIT_REPOSITORY "${_ptyshark_default_dock_url}"
    CACHE STRING "QmlTui.Dock git repository URL when fetched via FetchContent")
set(QMLTUI_DOCK_GIT_TAG "${_ptyshark_default_dock_ref}"
    CACHE STRING "QmlTui.Dock git branch, tag, or commit when fetched via FetchContent")

if(NOT FETCHCONTENT_SOURCE_DIR_QMLTUI_DOCK)
    find_package(QmlTuiDock 0.6 CONFIG QUIET)
endif()

if(NOT QmlTuiDock_FOUND AND PTYSHARK_USE_LOCAL_SIBLINGS
   AND NOT QmlTuiDock_DIR AND NOT FETCHCONTENT_SOURCE_DIR_QMLTUI_DOCK
   AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../qmltui/dock/CMakeLists.txt")
    get_filename_component(_ptyshark_sibling_dock
        "${CMAKE_CURRENT_SOURCE_DIR}/../qmltui/dock" ABSOLUTE)
    set(FETCHCONTENT_SOURCE_DIR_QMLTUI_DOCK "${_ptyshark_sibling_dock}")
endif()

if(QmlTuiDock_FOUND)
    message(STATUS "Found QmlTuiDock ${QmlTuiDock_VERSION}: ${QmlTuiDock_DIR}")
else()
    message(STATUS
        "QmlTuiDock >= 0.6 was not found (set QmlTuiDock_DIR or CMAKE_PREFIX_PATH to use a system install); "
        "using FetchContent (${QMLTUI_DOCK_GIT_REPOSITORY} @ ${QMLTUI_DOCK_GIT_TAG})")
    include(FetchContent)
    _ptyshark_git_shallow_for_ref("${QMLTUI_DOCK_GIT_TAG}" _qmltui_dock_git_shallow)
    FetchContent_Declare(
        qmltui_dock
        GIT_REPOSITORY ${QMLTUI_DOCK_GIT_REPOSITORY}
        GIT_TAG        ${QMLTUI_DOCK_GIT_TAG}
        GIT_SHALLOW    ${_qmltui_dock_git_shallow}
        ${_ptyshark_fc_exclude_args}
    )
    FetchContent_MakeAvailable(qmltui_dock)
endif()

set(PTYSHARK_HAS_PTYVIEW FALSE)
if(PTYSHARK_ENABLE_PTYVIEW)
    if(NOT CMAKE_SYSTEM_NAME MATCHES "Linux|Darwin")
        message(WARNING "PTYSHARK_ENABLE_PTYVIEW=ON requested on unsupported platform (${CMAKE_SYSTEM_NAME}); disabling embedded PtyView.")
    else()
        set(QMLTUI_PTYVIEW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(QMLTUI_PTYVIEW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(QMLTUI_PTYVIEW_INSTALL OFF CACHE BOOL "" FORCE)
        set(QMLTUI_PTYVIEW_GIT_REPOSITORY "${_ptyshark_default_ptyview_url}"
            CACHE STRING "QmlTui.PtyView git repository URL when fetched via FetchContent")
        set(QMLTUI_PTYVIEW_GIT_TAG "${_ptyshark_default_ptyview_ref}"
            CACHE STRING "QmlTui.PtyView git branch, tag, or commit when fetched via FetchContent")

        if(NOT FETCHCONTENT_SOURCE_DIR_QMLTUI_PTYVIEW)
            find_package(QmlTuiPtyView 0.6 CONFIG QUIET)
        endif()

        if(NOT QmlTuiPtyView_FOUND AND PTYSHARK_USE_LOCAL_SIBLINGS
           AND NOT QmlTuiPtyView_DIR AND NOT FETCHCONTENT_SOURCE_DIR_QMLTUI_PTYVIEW)
            foreach(_ptyview_cand IN ITEMS
                "${CMAKE_CURRENT_SOURCE_DIR}/../qmltui/ptyview"
                "${CMAKE_CURRENT_SOURCE_DIR}/../qmltui/apps/build/_deps/qmltui_ptyview-src"
            )
                if(EXISTS "${_ptyview_cand}/CMakeLists.txt")
                    get_filename_component(_ptyshark_sibling_ptyview "${_ptyview_cand}" ABSOLUTE)
                    set(FETCHCONTENT_SOURCE_DIR_QMLTUI_PTYVIEW "${_ptyshark_sibling_ptyview}")
                    break()
                endif()
            endforeach()
        endif()

        if(QmlTuiPtyView_FOUND)
            message(STATUS "Found QmlTuiPtyView ${QmlTuiPtyView_VERSION}: ${QmlTuiPtyView_DIR}")
        else()
            message(STATUS
                "QmlTuiPtyView >= 0.6 was not found (set QmlTuiPtyView_DIR or CMAKE_PREFIX_PATH to use a system install); "
                "using FetchContent (${QMLTUI_PTYVIEW_GIT_REPOSITORY} @ ${QMLTUI_PTYVIEW_GIT_TAG})")
            include(FetchContent)
            _ptyshark_git_shallow_for_ref("${QMLTUI_PTYVIEW_GIT_TAG}" _qmltui_ptyview_git_shallow)
            FetchContent_Declare(
                qmltui_ptyview
                GIT_REPOSITORY ${QMLTUI_PTYVIEW_GIT_REPOSITORY}
                GIT_TAG        ${QMLTUI_PTYVIEW_GIT_TAG}
                GIT_SHALLOW    ${_qmltui_ptyview_git_shallow}
                ${_ptyshark_fc_exclude_args}
            )
            FetchContent_MakeAvailable(qmltui_ptyview)
        endif()
        set(PTYSHARK_HAS_PTYVIEW TRUE)
    endif()
endif()

set(_ptyshark_version_override "${PTYSHARK_VERSION_OVERRIDE}")
if(NOT _ptyshark_version_override AND DEFINED ENV{PTYSHARK_VERSION_OVERRIDE} AND NOT "$ENV{PTYSHARK_VERSION_OVERRIDE}" STREQUAL "")
    set(_ptyshark_version_override "$ENV{PTYSHARK_VERSION_OVERRIDE}")
endif()

set(PTYSHARK_DISPLAY_VERSION "${ptyshark_VERSION}")
set(PTYSHARK_GIT_DESCRIBE "")
if(_ptyshark_version_override)
    string(REGEX REPLACE "^[vV]([0-9])" "\\1" PTYSHARK_DISPLAY_VERSION "${_ptyshark_version_override}")
else()
    find_package(Git QUIET)
    if(GIT_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}" describe --tags --always --dirty
            RESULT_VARIABLE _ptyshark_git_rc
            OUTPUT_VARIABLE _ptyshark_git_desc
            ERROR_QUIET
            OUTPUT_STRIP_TRAILING_WHITESPACE
        )
        if(_ptyshark_git_rc EQUAL 0 AND _ptyshark_git_desc)
            if(NOT _ptyshark_git_desc STREQUAL "v${PTYSHARK_DISPLAY_VERSION}"
               AND NOT _ptyshark_git_desc STREQUAL "${PTYSHARK_DISPLAY_VERSION}")
                set(PTYSHARK_GIT_DESCRIBE "${_ptyshark_git_desc}")
            endif()
        endif()
    endif()
endif()

set(PTYSHARK_QMLTUI_VERSION "")
if(QmlTui_VERSION)
    set(PTYSHARK_QMLTUI_VERSION "${QmlTui_VERSION}")
elseif(DEFINED qmltui_SOURCE_DIR AND EXISTS "${qmltui_SOURCE_DIR}/CMakeLists.txt")
    get_directory_property(_ptyshark_qmltui_ver
        DIRECTORY "${qmltui_SOURCE_DIR}"
        DEFINITION PROJECT_VERSION)
    if(_ptyshark_qmltui_ver)
        set(PTYSHARK_QMLTUI_VERSION "${_ptyshark_qmltui_ver}")
    endif()
endif()

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ptyshark_version.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/ptyshark_version.h"
    @ONLY
)

set(_ptyshark_werror_opts)
if(WERROR_COMMON_FLAGS)
    separate_arguments(_ptyshark_werror_opts NATIVE_COMMAND "${WERROR_COMMON_FLAGS}")
endif()

function(_ptyshark_apply_warnings target_name)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wno-format-nonliteral)
    elseif(MSVC)
        target_compile_options(${target_name} PRIVATE /W3)
    endif()
    if(_ptyshark_werror_opts)
        target_compile_options(${target_name} PRIVATE ${_ptyshark_werror_opts})
    endif()
endfunction()

function(_ptyshark_configure_rpath target_name)
    if(UNIX AND NOT APPLE)
        set(_install_rpath "\$ORIGIN;\$ORIGIN/../${CMAKE_INSTALL_LIBDIR};\$ORIGIN/../lib")
        list(REMOVE_DUPLICATES _install_rpath)
        target_link_options(${target_name} PRIVATE "-Wl,--disable-new-dtags")
        set_target_properties(${target_name} PROPERTIES
            BUILD_RPATH "${PTYSHARK_WS_RUNTIME_DIR};\$ORIGIN;\$ORIGIN/../lib"
            INSTALL_RPATH "${_install_rpath}"
        )
    elseif(APPLE)
        set(_install_rpath "@executable_path;@executable_path/../${CMAKE_INSTALL_LIBDIR};@executable_path/../lib;@executable_path/../Frameworks")
        list(REMOVE_DUPLICATES _install_rpath)
        set_target_properties(${target_name} PROPERTIES
            BUILD_RPATH "${PTYSHARK_WS_RUNTIME_DIR};@executable_path;@executable_path/../lib"
            INSTALL_RPATH "${_install_rpath}"
        )
    endif()
endfunction()

set(PTYSHARK_CORE_SRC
    src/core/packet_list_layout.cpp
    src/core/path_utils.cpp
    src/core/ptyshark_types.cpp
    src/core/capture_session.cpp
    src/core/terminal_color_util.cpp
    src/app/app_bootstrap.cpp
    src/app/app_context.cpp
    src/app/cli_options.cpp
    src/app/follow_worker.cpp
    src/app/log_redirection.cpp
    src/app/version_info.cpp
    src/runtime/terminal_callbacks.cpp
    src/runtime/wireshark_runtime.cpp
    src/services/filter_suggestion_service.cpp
    src/services/follow_protocol.cpp
    src/services/follow_stream_engine.cpp
    src/services/follow_stream_worker_client.cpp
    src/services/live_capture_controller.cpp
    src/services/packet_search_controller.cpp
    src/services/run_session_controller.cpp
    src/services/settings_store.cpp
    src/services/stream_discovery.cpp
    src/services/tls_keylog_session.cpp
    src/services/tls_stream_correlator.cpp
    src/services/traffic_telemetry.cpp
    src/models/file_browser_model.cpp
    src/models/filter_suggestion_model.cpp
    src/models/follow_stream_model.cpp
    src/models/interface_list_model.cpp
    src/models/packet_bytes_controller.cpp
    src/models/tui_packet_colorizer.cpp
    src/models/tui_packet_list_model.cpp
    src/models/tui_proto_tree_model.cpp
)
set(PTYSHARK_CORE_HEADERS
    src/core/packet_list_layout.h
    src/core/path_utils.h
    src/core/ptyshark_types.h
    src/core/capture_session.h
    src/core/terminal_color_util.h
    src/app/app_bootstrap.h
    src/app/app_context.h
    src/app/cli_options.h
    src/app/follow_worker.h
    src/app/log_redirection.h
    src/app/version_info.h
    src/runtime/terminal_callbacks.h
    src/runtime/wireshark_runtime.h
    src/services/filter_suggestion_service.h
    src/services/follow_protocol.h
    src/services/follow_stream_engine.h
    src/services/follow_stream_worker_client.h
    src/services/live_capture_controller.h
    src/services/packet_search_controller.h
    src/services/run_session_controller.h
    src/services/settings_store.h
    src/services/stream_discovery.h
    src/services/tls_keylog_session.h
    src/services/tls_stream_correlator.h
    src/services/traffic_telemetry.h
    src/models/file_browser_model.h
    src/models/filter_suggestion_model.h
    src/models/follow_stream_model.h
    src/models/interface_list_model.h
    src/models/packet_bytes_controller.h
    src/models/tui_packet_colorizer.h
    src/models/tui_packet_list_model.h
    src/models/tui_proto_tree_model.h
)

add_library(ptyshark_core STATIC
    ${PTYSHARK_CORE_SRC}
    ${PTYSHARK_CORE_HEADERS}
)
set_target_properties(ptyshark_core PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    LINK_INTERFACE_MULTIPLICITY 2
)
_ptyshark_apply_warnings(ptyshark_core)
target_include_directories(ptyshark_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_BINARY_DIR}/generated"
    PRIVATE
        # qmltyperegistrar emits #if __has_include(<basename.h>) for QML-registered headers.
        "${CMAKE_CURRENT_SOURCE_DIR}/src/app"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/core"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/models"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/services"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/views"
)
target_link_libraries(ptyshark_core PUBLIC
    Qt6::Core
    Qt6::Qml
    QmlTui::Core
    QmlTui::Controls
    QmlTui::Dock
    $<$<BOOL:${PTYSHARK_HAS_PTYVIEW}>:QmlTui::PtyView>
    Wireshark::TuiBridge
)
if(PTYSHARK_HAS_PTYVIEW)
    target_compile_definitions(ptyshark_core PUBLIC PTYSHARK_HAS_PTYVIEW=1)
endif()
add_dependencies(ptyshark_core ptyshark_wireshark_deps)

set(ptyshark_qml_args)
set(_ptyshark_qml_deps)
set(_ptyshark_qml_import_paths)
set(_ptyshark_export_qml_dirs)
get_target_property(qmltui_is_imported QmlTui::Core IMPORTED)
if(qmltui_is_imported)
    if(QmlTui_QML_IMPORT_PATH)
        list(APPEND _ptyshark_qml_import_paths "${QmlTui_QML_IMPORT_PATH}")
        list(APPEND _ptyshark_export_qml_dirs "${QmlTui_QML_IMPORT_PATH}")
    endif()
    list(APPEND _ptyshark_qml_deps
        QmlTui
        QmlTui.Controls
    )
else()
    if(QT_QML_OUTPUT_DIRECTORY)
        list(APPEND _ptyshark_export_qml_dirs "${QT_QML_OUTPUT_DIRECTORY}")
    endif()
    list(APPEND _ptyshark_qml_deps
        TARGET QmlTui::Core
        TARGET QmlTui::Controls
    )
endif()
get_target_property(qmltui_dock_is_imported QmlTui::Dock IMPORTED)
if(qmltui_dock_is_imported)
    if(QmlTuiDock_QML_IMPORT_PATH)
        list(APPEND _ptyshark_qml_import_paths "${QmlTuiDock_QML_IMPORT_PATH}")
        list(APPEND _ptyshark_export_qml_dirs "${QmlTuiDock_QML_IMPORT_PATH}")
    endif()
    list(APPEND _ptyshark_qml_deps
        QmlTui.Dock
    )
else()
    if(QT_QML_OUTPUT_DIRECTORY)
        list(APPEND _ptyshark_export_qml_dirs "${QT_QML_OUTPUT_DIRECTORY}")
    endif()
    list(APPEND _ptyshark_qml_deps
        TARGET QmlTuiDock
    )
endif()
set(qmltui_ptyview_is_imported FALSE)
if(PTYSHARK_HAS_PTYVIEW)
    get_target_property(qmltui_ptyview_is_imported QmlTui::PtyView IMPORTED)
    if(qmltui_ptyview_is_imported)
        if(QmlTuiPtyView_QML_IMPORT_PATH)
            list(APPEND _ptyshark_qml_import_paths "${QmlTuiPtyView_QML_IMPORT_PATH}")
            list(APPEND _ptyshark_export_qml_dirs "${QmlTuiPtyView_QML_IMPORT_PATH}")
        endif()
        list(APPEND _ptyshark_qml_deps
            QmlTui.PtyView
        )
    else()
        if(QT_QML_OUTPUT_DIRECTORY)
            list(APPEND _ptyshark_export_qml_dirs "${QT_QML_OUTPUT_DIRECTORY}")
        endif()
        list(APPEND _ptyshark_qml_deps
            TARGET QmlTuiPtyView
        )
    endif()
endif()
if(_ptyshark_qml_import_paths)
    list(REMOVE_DUPLICATES _ptyshark_qml_import_paths)
    list(APPEND ptyshark_qml_args IMPORT_PATH ${_ptyshark_qml_import_paths})
endif()
if(_ptyshark_export_qml_dirs)
    list(REMOVE_DUPLICATES _ptyshark_export_qml_dirs)
endif()
string(JOIN "\n" _ptyshark_export_qml_dirs_text ${_ptyshark_export_qml_dirs})
file(WRITE "${CMAKE_BINARY_DIR}/ptyshark_qml_import_paths.txt" "${_ptyshark_export_qml_dirs_text}\n")

list(APPEND ptyshark_qml_args DEPENDENCIES ${_ptyshark_qml_deps})

set_source_files_properties(src/qml/Theme.qml src/qml/LayoutMetrics.qml src/qml/ShortcutRegistry.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
if(PTYSHARK_HAS_PTYVIEW)
    set(_ptyshark_process_terminal_qml src/qml/panes/ProcessTerminalBody.qml)
else()
    set(_ptyshark_process_terminal_qml src/qml/panes/ProcessTerminalBodyFallback.qml)
    set_source_files_properties(src/qml/panes/ProcessTerminalBodyFallback.qml PROPERTIES
        QT_RESOURCE_ALIAS src/qml/panes/ProcessTerminalBody.qml
        QT_QML_SOURCE_TYPENAME ProcessTerminalBody
    )
endif()
qt_add_qml_module(ptyshark_core
    URI Ptyshark
    SOURCES
        src/app/app_context.h
        src/core/ptyshark_types.h
        src/core/capture_session.h
        src/views/activity_sparkline.cpp src/views/activity_sparkline.h
        src/views/dim_scrim.cpp src/views/dim_scrim.h
        src/views/packet_bytes_view.cpp src/views/packet_bytes_view.h
        src/models/file_browser_model.h
        src/models/filter_suggestion_model.h
        src/models/follow_stream_model.h
        src/models/interface_list_model.h
        src/models/packet_bytes_controller.h
        src/models/tui_proto_tree_model.h
        src/services/live_capture_controller.h
        src/services/packet_search_controller.h
        src/services/run_session_controller.h
        src/services/settings_store.h
        src/services/traffic_telemetry.h
    QML_FILES
        src/qml/Main.qml
        src/qml/LayoutMetrics.qml
        src/qml/OverlayCoordinator.qml
        src/qml/ShortcutRegistry.qml
        src/qml/Theme.qml
        src/qml/components/ActionPill.qml
        src/qml/components/BottomBar.qml
        src/qml/components/CopyToast.qml
        src/qml/components/FilterBar.qml
        src/qml/components/FindBar.qml
        src/qml/components/GoToBar.qml
        src/qml/components/HeaderBar.qml
        src/qml/components/HorizontalRule.qml
        src/qml/components/ModalDialog.qml
        src/qml/components/SelectablePill.qml
        src/qml/components/StatusBar.qml
        src/qml/panes/PacketListPane.qml
        src/qml/panes/PacketDetailsPane.qml
        src/qml/panes/PacketBytesPane.qml
        src/qml/panes/ProcessPane.qml
        ${_ptyshark_process_terminal_qml}
        src/qml/panes/WorkspaceDock.qml
        src/qml/popups/FieldActionPopup.qml
        src/qml/popups/FileDialogLists.qml
        src/qml/popups/FilterSuggestionsPopup.qml
        src/qml/popups/FollowStreamFooter.qml
        src/qml/popups/FollowStreamHeader.qml
        src/qml/popups/FollowStreamPopup.qml
        src/qml/popups/HelpPopup.qml
        src/qml/popups/InterfacePicker.qml
        src/qml/popups/OpenCapturePopup.qml
        src/qml/popups/SaveCapturePopup.qml
        src/qml/popups/SettingsCategoryRail.qml
        src/qml/popups/SettingsOptionsPane.qml
        src/qml/popups/SettingsPopup.qml
        src/qml/popups/UnsavedCapturePopup.qml
        src/qml/themes/Base.qml
        src/qml/themes/WiresharkDark.qml
        src/qml/themes/WiresharkLight.qml
        src/qml/themes/TerminalDefault.qml
    ${ptyshark_qml_args}
)

if(TARGET ptyshark_core_qmllint AND NOT TARGET ptyshark_qmllint)
    add_custom_target(ptyshark_qmllint DEPENDS ptyshark_core_qmllint)
endif()

if(PTYSHARK_EMBED_BUILD_QML_PATHS)
    if(qmltui_is_imported)
        if(QmlTui_QML_IMPORT_PATH)
            target_compile_definitions(ptyshark_core PUBLIC
                PTYSHARK_QML_IMPORT_PATH="${QmlTui_QML_IMPORT_PATH}"
            )
        endif()
    else()
        if(QT_QML_OUTPUT_DIRECTORY)
            target_compile_definitions(ptyshark_core PUBLIC
                PTYSHARK_QML_IMPORT_PATH="${QT_QML_OUTPUT_DIRECTORY}"
            )
        endif()
    endif()
    if(qmltui_dock_is_imported)
        if(QmlTuiDock_QML_IMPORT_PATH
           AND NOT QmlTuiDock_QML_IMPORT_PATH STREQUAL QmlTui_QML_IMPORT_PATH)
            target_compile_definitions(ptyshark_core PUBLIC
                PTYSHARK_DOCK_QML_IMPORT_PATH="${QmlTuiDock_QML_IMPORT_PATH}"
            )
        endif()
    elseif(qmltui_is_imported AND QT_QML_OUTPUT_DIRECTORY)
        target_compile_definitions(ptyshark_core PUBLIC
            PTYSHARK_DOCK_QML_IMPORT_PATH="${QT_QML_OUTPUT_DIRECTORY}"
        )
    endif()
    if(PTYSHARK_HAS_PTYVIEW)
        if(qmltui_ptyview_is_imported)
            if(QmlTuiPtyView_QML_IMPORT_PATH
               AND NOT QmlTuiPtyView_QML_IMPORT_PATH STREQUAL QmlTui_QML_IMPORT_PATH)
                target_compile_definitions(ptyshark_core PUBLIC
                    PTYSHARK_PTYVIEW_QML_IMPORT_PATH="${QmlTuiPtyView_QML_IMPORT_PATH}"
                )
            endif()
        elseif(qmltui_is_imported AND QT_QML_OUTPUT_DIRECTORY)
            target_compile_definitions(ptyshark_core PUBLIC
                PTYSHARK_PTYVIEW_QML_IMPORT_PATH="${QT_QML_OUTPUT_DIRECTORY}"
            )
        endif()
    endif()
endif()
if(DEFINED QMLTUI_INSTALL_QMLDIR AND QMLTUI_INSTALL_QMLDIR)
    set(_ptyshark_install_qmldir "${QMLTUI_INSTALL_QMLDIR}")
else()
    set(_ptyshark_install_qmldir "${CMAKE_INSTALL_LIBDIR}/qml")
endif()
if(IS_ABSOLUTE "${_ptyshark_install_qmldir}")
    set(_ptyshark_install_qmldir_abs "${_ptyshark_install_qmldir}")
else()
    set(_ptyshark_install_qmldir_abs "${CMAKE_INSTALL_PREFIX}/${_ptyshark_install_qmldir}")
endif()
if(IS_ABSOLUTE "${CMAKE_INSTALL_BINDIR}")
    set(_ptyshark_install_bindir_abs "${CMAKE_INSTALL_BINDIR}")
else()
    set(_ptyshark_install_bindir_abs "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}")
endif()
file(RELATIVE_PATH _tui_installed_qml_rel
    "${_ptyshark_install_bindir_abs}"
    "${_ptyshark_install_qmldir_abs}")
target_compile_definitions(ptyshark_core PUBLIC
    PTYSHARK_INSTALLED_QML_REL_PATH="${_tui_installed_qml_rel}"
)
if(WIN32)
    target_compile_definitions(ptyshark_core PUBLIC NOMINMAX)
endif()

# When QmlTui modules are built in-tree with BUILD_SHARED_LIBS=ON, QML module
# plugins are loaded dynamically at runtime rather than linked by ptyshark.
# Add build-order dependencies so targeted builds (`ninja ptyshark`)
# also build the runtime plugins into ${QT_QML_OUTPUT_DIRECTORY}.
foreach(_qmltui_plugin IN ITEMS QmlTuiCoreplugin QmlTuiControlsplugin QmlTuiDockplugin QmlTuiPtyViewplugin)
    if(TARGET ${_qmltui_plugin})
        add_dependencies(ptyshark_core ${_qmltui_plugin})
    endif()
endforeach()
if(UNIX)
    if(IS_ABSOLUTE "${CMAKE_INSTALL_LIBDIR}")
        set(_ptyshark_install_libdir_abs "${CMAKE_INSTALL_LIBDIR}")
    else()
        set(_ptyshark_install_libdir_abs "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_LIBDIR}")
    endif()
    file(RELATIVE_PATH _qml_core_to_lib "${_ptyshark_install_qmldir_abs}/QmlTui" "${_ptyshark_install_libdir_abs}")
    file(RELATIVE_PATH _qml_sub_to_lib "${_ptyshark_install_qmldir_abs}/QmlTui/Controls" "${_ptyshark_install_libdir_abs}")
    if(APPLE)
        set(_rpath_origin "@loader_path")
    else()
        set(_rpath_origin "\$ORIGIN")
    endif()
    if(NOT qmltui_is_imported)
        if(TARGET QmlTuiCoreplugin)
            if(NOT APPLE)
                target_link_options(QmlTuiCoreplugin PRIVATE "-Wl,--disable-new-dtags")
            endif()
            set_target_properties(QmlTuiCoreplugin PROPERTIES
                BUILD_RPATH "${_rpath_origin}/../../run;${_rpath_origin}/../../lib"
                INSTALL_RPATH "${_rpath_origin}/${_qml_core_to_lib};${_rpath_origin}/../../lib"
            )
        endif()
        if(TARGET QmlTuiControlsplugin)
            if(NOT APPLE)
                target_link_options(QmlTuiControlsplugin PRIVATE "-Wl,--disable-new-dtags")
            endif()
            set_target_properties(QmlTuiControlsplugin PROPERTIES
                BUILD_RPATH "${_rpath_origin}/../../../run;${_rpath_origin}/../../../lib"
                INSTALL_RPATH "${_rpath_origin}/${_qml_sub_to_lib};${_rpath_origin}/../../../lib"
            )
        endif()
    endif()
    if(NOT qmltui_dock_is_imported AND TARGET QmlTuiDockplugin)
        if(NOT APPLE)
            target_link_options(QmlTuiDockplugin PRIVATE "-Wl,--disable-new-dtags")
        endif()
        set_target_properties(QmlTuiDockplugin PROPERTIES
            BUILD_RPATH "${_rpath_origin}/../../../run;${_rpath_origin}/../../../lib"
            INSTALL_RPATH "${_rpath_origin}/${_qml_sub_to_lib};${_rpath_origin}/../../../lib"
        )
    endif()
    if(PTYSHARK_HAS_PTYVIEW AND NOT qmltui_ptyview_is_imported AND TARGET QmlTuiPtyViewplugin)
        if(NOT APPLE)
            target_link_options(QmlTuiPtyViewplugin PRIVATE "-Wl,--disable-new-dtags")
        endif()
        set_target_properties(QmlTuiPtyViewplugin PROPERTIES
            BUILD_RPATH "${_rpath_origin}/../../../run;${_rpath_origin}/../../../lib"
            INSTALL_RPATH "${_rpath_origin}/${_qml_sub_to_lib};${_rpath_origin}/../../../lib"
        )
    endif()
endif()

# Production executable: runtime CLI + interactive QML + --follow-worker only
# (zero Qt6::Test and zero QmlTui::Runner linkage).
set(ptyshark_FILES src/main.cpp)
if(WIN32 AND PTYSHARK_WS_WIN32_RC_FILE)
    list(APPEND ptyshark_FILES "${PTYSHARK_WS_WIN32_RC_FILE}")
endif()
# Use add_executable rather than qt_add_executable: Wireshark's Win32 .rc already embeds
# a manifest, and Qt 6.12's qt_add_executable finalizer injects a conflicting manifest
# (causing CVTRES CVT1100 on MSVC).
add_executable(ptyshark ${ptyshark_FILES})
if(MSVC AND PTYSHARK_WS_WIN32_RC_FILE)
    # Wireshark's generated ptyshark.rc embeds RT_MANIFEST (resource 1); disable CMake/MSVC's
    # automatic manifest generation to avoid CVTRES CVT1100 duplicate manifest errors.
    target_link_options(ptyshark PRIVATE /MANIFEST:NO)
endif()
_ptyshark_apply_warnings(ptyshark)
add_dependencies(ptyshark ptyshark_wireshark_deps)
target_link_libraries(ptyshark PRIVATE ptyshark_core ptyshark_coreplugin)
_ptyshark_configure_rpath(ptyshark)

install(TARGETS ptyshark RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if(PTYSHARK_WS_DUMPCAP_FILE)
    install(PROGRAMS "${PTYSHARK_WS_DUMPCAP_FILE}"
        DESTINATION ${CMAKE_INSTALL_BINDIR}
        OPTIONAL
    )
endif()

if(PTYSHARK_WS_RUNTIME_DIR)
    if(WIN32)
        install(DIRECTORY "${PTYSHARK_WS_RUNTIME_DIR}/"
            DESTINATION ${CMAKE_INSTALL_BINDIR}
            FILES_MATCHING PATTERN "*.dll"
        )
    elseif(APPLE)
        install(DIRECTORY "${PTYSHARK_WS_RUNTIME_DIR}/"
            DESTINATION ${CMAKE_INSTALL_LIBDIR}
            FILES_MATCHING
                PATTERN "libwireshark*.dylib"
                PATTERN "libwiretap*.dylib"
                PATTERN "libwsutil*.dylib"
        )
    else()
        install(DIRECTORY "${PTYSHARK_WS_RUNTIME_DIR}/"
            DESTINATION ${CMAKE_INSTALL_LIBDIR}
            FILES_MATCHING
                PATTERN "libwireshark.so*"
                PATTERN "libwiretap.so*"
                PATTERN "libwsutil.so*"
        )
    endif()
endif()

if(PTYSHARK_WS_DATA_DIR)
    if(WIN32)
        set(_ptyshark_install_ws_datadir "${CMAKE_INSTALL_BINDIR}")
    else()
        set(_ptyshark_install_ws_datadir "${CMAKE_INSTALL_DATADIR}/wireshark")
    endif()
    if(PTYSHARK_WS_MULTI_CONFIG)
        # Multi-config PTYSHARK_WS_DATA_DIR contains generator expressions ($<CONFIG>),
        # so defer path resolution to install time rather than configure-time IS_DIRECTORY.
        foreach(_ws_data_entry IN ITEMS
            coloring_rules.jsonc colorfilters wka cfilters dfilters dmacros
            smi_modules ipmap.html diameter dtds json profiles protobuf
            qualcomm radius tpncp trdp wimaxasncp
        )
            install(DIRECTORY "${PTYSHARK_WS_DATA_DIR}/${_ws_data_entry}"
                DESTINATION "${_ptyshark_install_ws_datadir}"
                OPTIONAL
            )
            install(FILES "${PTYSHARK_WS_DATA_DIR}/${_ws_data_entry}"
                DESTINATION "${_ptyshark_install_ws_datadir}"
                OPTIONAL
            )
        endforeach()
    elseif(IS_DIRECTORY "${PTYSHARK_WS_DATA_DIR}")
        foreach(_ws_data_entry IN ITEMS
            coloring_rules.jsonc colorfilters wka cfilters dfilters dmacros
            smi_modules ipmap.html diameter dtds json profiles protobuf
            qualcomm radius tpncp trdp wimaxasncp
        )
            if(IS_DIRECTORY "${PTYSHARK_WS_DATA_DIR}/${_ws_data_entry}")
                install(DIRECTORY "${PTYSHARK_WS_DATA_DIR}/${_ws_data_entry}"
                    DESTINATION "${_ptyshark_install_ws_datadir}"
                )
            elseif(EXISTS "${PTYSHARK_WS_DATA_DIR}/${_ws_data_entry}")
                install(FILES "${PTYSHARK_WS_DATA_DIR}/${_ws_data_entry}"
                    DESTINATION "${_ptyshark_install_ws_datadir}"
                )
            endif()
        endforeach()
    endif()
endif()

if(NOT qmltui_is_imported)
    if(BUILD_SHARED_LIBS)
        foreach(_qmltui_lib IN ITEMS QmlTuiCore QmlTuiControls)
            if(TARGET ${_qmltui_lib})
                install(TARGETS ${_qmltui_lib}
                    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
                    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
                )
            endif()
        endforeach()
    endif()
    if(QT_QML_OUTPUT_DIRECTORY)
        install(DIRECTORY "${QT_QML_OUTPUT_DIRECTORY}/QmlTui"
            DESTINATION "${_ptyshark_install_qmldir}"
            FILES_MATCHING
                PATTERN "qmldir"
                PATTERN "*.qml"
                PATTERN "*.qmltypes"
                PATTERN "*.so*"
                PATTERN "*.dylib"
                PATTERN "*.dll"
                PATTERN "Dock" EXCLUDE
                PATTERN "PtyView" EXCLUDE
        )
    endif()
endif()

if(NOT qmltui_dock_is_imported)
    if(BUILD_SHARED_LIBS AND TARGET QmlTuiDock)
        install(TARGETS QmlTuiDock
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        )
    endif()
    if(QT_QML_OUTPUT_DIRECTORY)
        install(DIRECTORY "${QT_QML_OUTPUT_DIRECTORY}/QmlTui/Dock"
            DESTINATION "${_ptyshark_install_qmldir}/QmlTui"
            FILES_MATCHING
                PATTERN "qmldir"
                PATTERN "*.qml"
                PATTERN "*.qmltypes"
                PATTERN "*.so*"
                PATTERN "*.dylib"
                PATTERN "*.dll"
        )
    endif()
endif()

if(PTYSHARK_HAS_PTYVIEW AND NOT qmltui_ptyview_is_imported)
    if(BUILD_SHARED_LIBS AND TARGET QmlTuiPtyView)
        install(TARGETS QmlTuiPtyView
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        )
    endif()
    if(QT_QML_OUTPUT_DIRECTORY)
        install(DIRECTORY "${QT_QML_OUTPUT_DIRECTORY}/QmlTui/PtyView"
            DESTINATION "${_ptyshark_install_qmldir}/QmlTui"
            FILES_MATCHING
                PATTERN "qmldir"
                PATTERN "*.qml"
                PATTERN "*.qmltypes"
                PATTERN "*.so*"
                PATTERN "*.dylib"
                PATTERN "*.dll"
        )
    endif()
endif()

if(WIN32)
    set(_tui_windeployqt "${QT_WINDEPLOYQT_EXECUTABLE}")
    if(NOT _tui_windeployqt AND TARGET Qt6::qmake)
        get_target_property(_tui_qmake Qt6::qmake IMPORTED_LOCATION)
        get_filename_component(_tui_qt_bin "${_tui_qmake}" DIRECTORY)
        find_program(_tui_windeployqt NAMES windeployqt windeployqt-qt6 HINTS "${_tui_qt_bin}")
    endif()
    if(_tui_windeployqt)
        get_filename_component(_tui_qt_bin_dir "${_tui_windeployqt}" DIRECTORY)
        set(_tui_windeployqt_common_args
            ${QT_WINDEPLOYQT_EXTRA_ARGS}
            --no-compiler-runtime
            --no-translations
            --no-opengl-sw
            --verbose 0
        )
        # Deploy Qt6Qml DLLs and Qt QML modules (e.g. QtQml) alongside ptyshark.exe.
        add_custom_command(TARGET ptyshark POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E env "PATH=${_tui_qt_bin_dir};$ENV{PATH}"
                "${_tui_windeployqt}"
                ${_tui_windeployqt_common_args}
                $<$<BOOL:${MSVC}>:--pdb>
                --qmldir "${CMAKE_CURRENT_SOURCE_DIR}/src/qml"
                "$<TARGET_FILE:ptyshark>"
            COMMENT "Deploying Qt QML runtime for ptyshark"
        )
        install(CODE "
            set(_dest_exe \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/ptyshark.exe\")
            set(_saved_path \"\$ENV{PATH}\")
            set(ENV{PATH} \"${_tui_qt_bin_dir};\${_saved_path}\")
            execute_process(
                COMMAND \"${_tui_windeployqt}\"
                    ${_tui_windeployqt_common_args}
                    --qmldir \"${CMAKE_CURRENT_SOURCE_DIR}/src/qml\"
                    \"\${_dest_exe}\"
                RESULT_VARIABLE _windeployqt_rc
            )
            set(ENV{PATH} \"\${_saved_path}\")
            if(NOT _windeployqt_rc EQUAL 0)
                message(FATAL_ERROR \"windeployqt failed with exit code \${_windeployqt_rc} for \${_dest_exe}\")
            endif()
        ")
    endif()
endif()

if(ENABLE_PTYSHARK_TESTS)
    enable_testing()
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)

    # C++ QTest unit & integration suites
    add_executable(tst_ptyshark_units tests/unit/tst_ptyshark_units.cpp)
    _ptyshark_apply_warnings(tst_ptyshark_units)
    target_link_libraries(tst_ptyshark_units PRIVATE ptyshark_core Qt6::Test)
    _ptyshark_configure_rpath(tst_ptyshark_units)
    add_test(NAME tst_ptyshark_units COMMAND tst_ptyshark_units)
    set_tests_properties(tst_ptyshark_units PROPERTIES TIMEOUT 30 LABELS Unit)

    add_executable(tst_ptyshark_integration tests/unit/tst_ptyshark_integration.cpp)
    _ptyshark_apply_warnings(tst_ptyshark_integration)
    target_link_libraries(tst_ptyshark_integration PRIVATE ptyshark_core Qt6::Test)
    add_dependencies(tst_ptyshark_integration ptyshark)
    target_compile_definitions(tst_ptyshark_integration PRIVATE
        PTYSHARK_TEST_CAPTURES_DIR="${PTYSHARK_WIRESHARK_SOURCE_DIR}/test/captures"
        PTYSHARK_TEST_KEYS_DIR="${PTYSHARK_WIRESHARK_SOURCE_DIR}/test/keys"
    )
    _ptyshark_configure_rpath(tst_ptyshark_integration)
    add_test(NAME tst_ptyshark_integration COMMAND tst_ptyshark_integration)
    set_tests_properties(tst_ptyshark_integration PROPERTIES TIMEOUT 60 LABELS Integration)
    if(WIN32)
        # Prevent QPlainTestLogger from routing piped CTest output to OutputDebugStringA on Windows.
        set_tests_properties(tst_ptyshark_units tst_ptyshark_integration PROPERTIES
            ENVIRONMENT "QT_FORCE_STDERR_LOGGING=1"
        )
    endif()

    # Test-only harness executable (--inspect/--exercise/--benchmark + QmlTui::Runner)
    set(PTYSHARK_HARNESS_SRC
        tests/harness_main.cpp
        tests/inspect_harness.cpp
        tests/inspect_harness.h
    )
    add_executable(ptyshark_harness ${PTYSHARK_HARNESS_SRC})
    _ptyshark_apply_warnings(ptyshark_harness)
    target_link_libraries(ptyshark_harness PRIVATE ptyshark_core ptyshark_coreplugin Qt6::Test)
    if(TARGET QmlTui::Runner)
        target_link_libraries(ptyshark_harness PRIVATE QmlTui::Runner)
    else()
        message(WARNING
            "ENABLE_PTYSHARK_TESTS=ON but QmlTui::Runner target is unavailable; "
            "QmlTui Runner UI scenarios will not be registered.")
    endif()
    _ptyshark_configure_rpath(ptyshark_harness)

    set(_ptyshark_models_tshark "${PTYSHARK_WS_TSHARK_FILE}")
    if(NOT _ptyshark_models_tshark)
        set(_ptyshark_models_tshark "NONE")
    endif()
    add_test(NAME ptyshark_models
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_models.py"
            $<TARGET_FILE:ptyshark_harness> "${_ptyshark_models_tshark}"
            "${PTYSHARK_WIRESHARK_SOURCE_DIR}/test/captures"
            --prod $<TARGET_FILE:ptyshark>)
    set_tests_properties(ptyshark_models PROPERTIES TIMEOUT 180 LABELS Ptyshark)

    if(COMMAND qmltui_add_scenario)
        # Run every scenario with a clean, isolated WIRESHARK_CONFIG_DIR under ARTIFACT_DIR
        # and without ambient display/logging environment variables leaking from the host.
        set(_ptyshark_scenario_environment
            "WIRESHARK_CONFIG_DIR=<ARTIFACT_DIR>/profile"
            "--unset=PTYSHARK_LOG"
            "--unset=WIRESHARK_DATA_DIR"
            "--unset=DISPLAY"
            "--unset=WAYLAND_DISPLAY"
            "--unset=QT_QPA_PLATFORM"
        )

        foreach(_scenario IN ITEMS
            navigation_and_bytes
            follow_stream
            filter_autocomplete
            settings_and_dock
            find_goto_and_actions
            sort_mark_and_stream_export
            qa_regressions
            unsaved_and_too_small
        )
            qmltui_add_scenario(
                NAME "ptyshark_${_scenario}" TARGET ptyshark_harness
                SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/tests/scenarios/${_scenario}.js"
                ARGUMENTS -r "${PTYSHARK_WIRESHARK_SOURCE_DIR}/test/captures/dhcp.pcap"
                COLUMNS 120 ROWS 32 LABELS Ptyshark
                ARTIFACT_DIR "${CMAKE_CURRENT_BINARY_DIR}/artifacts/${_scenario}"
                MAKE_DIRECTORIES profile
                ENVIRONMENT ${_ptyshark_scenario_environment}
            )
        endforeach()

        qmltui_add_scenario(
            NAME "ptyshark_multibuffer_and_follow_proto" TARGET ptyshark_harness
            SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/tests/scenarios/multibuffer_and_follow_proto.js"
            ARGUMENTS -r "${PTYSHARK_WIRESHARK_SOURCE_DIR}/test/captures/http-brotli.pcapng"
            COLUMNS 120 ROWS 32 LABELS Ptyshark
            ARTIFACT_DIR "${CMAKE_CURRENT_BINARY_DIR}/artifacts/multibuffer_and_follow_proto"
            MAKE_DIRECTORIES profile
            ENVIRONMENT ${_ptyshark_scenario_environment}
        )

        if(PTYSHARK_HAS_PTYVIEW)
            qmltui_add_scenario(
                NAME "ptyshark_run_pane_and_keys" TARGET ptyshark_harness
                SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/tests/scenarios/run_pane_and_keys.js"
                ARGUMENTS
                    --run --run-no-capture --
                    /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_test_child.sh"
                COLUMNS 120 ROWS 34 LABELS Ptyshark
                ARTIFACT_DIR "${CMAKE_CURRENT_BINARY_DIR}/artifacts/run_pane_and_keys"
                MAKE_DIRECTORIES profile
                ENVIRONMENT ${_ptyshark_scenario_environment}
            )
        endif()

        # Deterministic README demo recording (run via: ctest --test-dir build -L Demo)
        # Writes to the build directory by default so ctest never mutates git-tracked doc/assets/.
        if(PTYSHARK_DEMO_UPDATE_DOCS)
            set(QMLTUI_RECORD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/doc/assets")
        else()
            set(QMLTUI_RECORD_DIR "${CMAKE_CURRENT_BINARY_DIR}/artifacts/demo")
        endif()
        file(MAKE_DIRECTORY "${QMLTUI_RECORD_DIR}")
        find_program(QMLTUI_AGG_EXECUTABLE NAMES agg HINTS "$ENV{HOME}/.cargo/bin")
        if(QMLTUI_AGG_EXECUTABLE)
            set(QMLTUI_RECORD_POST_COMMAND
                "${QMLTUI_AGG_EXECUTABLE}"
                --renderer resvg
                # Rose Pine (main) terminal palette: bg,fg,ansi0..15
                --theme "191724,e0def4,26233a,eb6f92,9ccfd8,f6c177,31748f,c4a7e7,ebbcba,e0def4,6e6a86,eb6f92,9ccfd8,f6c177,31748f,c4a7e7,ebbcba,e0def4"
                --text-font-family "JetBrainsMono Nerd Font,JetBrains Mono,Fira Code,SF Mono,Menlo,Consolas,DejaVu Sans Mono,Liberation Mono"
                --font-size 12
                --line-height 1.12
                --quiet
                "<CAST>"
                "<CAST_STEM>.gif"
            )
        endif()
        qmltui_add_scenario(
            NAME ptyshark_demo TARGET ptyshark_harness
            SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/tests/demo.js"
            ARGUMENTS -r "${PTYSHARK_WIRESHARK_SOURCE_DIR}/test/captures/http-brotli.pcapng"
            COLUMNS 148 ROWS 46
            CLOCK VIRTUAL
            RECORD demo.cast
            LABELS Demo
            ARTIFACT_DIR "${CMAKE_CURRENT_BINARY_DIR}/artifacts/demo"
            MAKE_DIRECTORIES profile
            ENVIRONMENT ${_ptyshark_scenario_environment}
        )
        # Allow headroom for agg resvg GIF encoding after the virtual-clock capture completes.
        set_tests_properties(ptyshark_demo PROPERTIES TIMEOUT 120)
    endif()
endif()

if(PTYSHARK_ENABLE_COVERAGE)
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/PtysharkCoverage.cmake")
    ptyshark_register_coverage_targets()
endif()

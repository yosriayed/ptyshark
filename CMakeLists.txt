# SPDX-License-Identifier: GPL-2.0-or-later
# Terminal UI frontend for Wireshark (wireshark-tui). No QtGui or QtWidgets objects are linked.
cmake_minimum_required(VERSION 3.22)

# Default compile_commands.json ON before project() initializes it empty in the cache.
option(CMAKE_EXPORT_COMPILE_COMMANDS
    "Enable/Disable output of compile commands during generation." ON)

project(wireshark-tui LANGUAGES C CXX)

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

option(ENABLE_WIRESHARK_TUI_TESTS "Enable wireshark-tui automated tests" ON)
option(WSTUI_ENABLE_COVERAGE "Instrument wireshark-tui targets for Clang source-based code coverage" OFF)
option(WSTUI_DEMO_UPDATE_DOCS "Write wstui_demo recordings directly into git-tracked doc/assets/" OFF)

function(_wstui_load_versions_env versions_file)
    if(NOT EXISTS "${versions_file}")
        return()
    endif()
    file(STRINGS "${versions_file}" _lines)
    foreach(_line IN LISTS _lines)
        string(STRIP "${_line}" _trimmed)
        if(_trimmed MATCHES "^([A-Z0-9_]+)=\"([^\"]*)\"$")
            set("WSTUI_DEFAULT_${CMAKE_MATCH_1}" "${CMAKE_MATCH_2}" PARENT_SCOPE)
        endif()
    endforeach()
endfunction()

_wstui_load_versions_env("${CMAKE_CURRENT_SOURCE_DIR}/versions.env")

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/wireshark-deps.cmake")

# Auto-discover sibling local QmlTui checkouts when enabled and not explicitly overridden.
if(WSTUI_USE_LOCAL_SIBLINGS)
    if(NOT QmlTui_DIR AND NOT FETCHCONTENT_SOURCE_DIR_QMLTUI
       AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../qmltui/qmltui/CMakeLists.txt")
        get_filename_component(_wstui_sibling_qmltui
            "${CMAKE_CURRENT_SOURCE_DIR}/../qmltui/qmltui" ABSOLUTE)
        set(FETCHCONTENT_SOURCE_DIR_QMLTUI "${_wstui_sibling_qmltui}")
    endif()
    if(NOT QmlTuiDock_DIR AND NOT FETCHCONTENT_SOURCE_DIR_QMLTUI_DOCK
       AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../qmltui/dock/CMakeLists.txt")
        get_filename_component(_wstui_sibling_dock
            "${CMAKE_CURRENT_SOURCE_DIR}/../qmltui/dock" ABSOLUTE)
        set(FETCHCONTENT_SOURCE_DIR_QMLTUI_DOCK "${_wstui_sibling_dock}")
    endif()
endif()

function(_wstui_git_shallow_for_ref ref out_var)
    # CMake regex does not support {m,n} quantifiers; check length + hex charset explicitly.
    string(LENGTH "${ref}" _ref_len)
    if(_ref_len GREATER_EQUAL 7 AND _ref_len LESS_EQUAL 40 AND "${ref}" MATCHES "^[0-9a-fA-F]+$")
        set(${out_var} FALSE PARENT_SCOPE)
    else()
        set(${out_var} TRUE PARENT_SCOPE)
    endif()
endfunction()

set(_wstui_default_qmltui_url "${WSTUI_DEFAULT_QMLTUI_GIT_URL}")
if(NOT _wstui_default_qmltui_url)
    set(_wstui_default_qmltui_url "https://github.com/qmltui/qmltui.git")
endif()
set(_wstui_default_qmltui_ref "${WSTUI_DEFAULT_QMLTUI_GIT_REF}")
if(NOT _wstui_default_qmltui_ref)
    set(_wstui_default_qmltui_ref "main")
endif()
set(_wstui_default_dock_url "${WSTUI_DEFAULT_QMLTUI_DOCK_GIT_URL}")
if(NOT _wstui_default_dock_url)
    set(_wstui_default_dock_url "https://github.com/qmltui/dock.git")
endif()
set(_wstui_default_dock_ref "${WSTUI_DEFAULT_QMLTUI_DOCK_GIT_REF}")
if(NOT _wstui_default_dock_ref)
    set(_wstui_default_dock_ref "main")
endif()

set(QMLTUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(QMLTUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(QMLTUI_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(QMLTUI_ENABLE_IMAGE OFF CACHE BOOL "" FORCE)
set(QMLTUI_ENABLE_PRIVATE_QT OFF CACHE BOOL "" FORCE)
set(QMLTUI_ENABLE_RUNNER ${ENABLE_WIRESHARK_TUI_TESTS} CACHE BOOL "" FORCE)
set(QMLTUI_GIT_REPOSITORY "${_wstui_default_qmltui_url}"
    CACHE STRING "QmlTui git repository URL when fetched via FetchContent")
set(QMLTUI_GIT_TAG "${_wstui_default_qmltui_ref}"
    CACHE STRING "QmlTui git branch, tag, or commit when fetched via FetchContent")

if(NOT FETCHCONTENT_SOURCE_DIR_QMLTUI)
    find_package(QmlTui 0.6 CONFIG QUIET)
endif()

if(QmlTui_FOUND)
    message(STATUS "Found QmlTui ${QmlTui_VERSION}: ${QmlTui_DIR}")
else()
    message(STATUS
        "QmlTui >= 0.6 was not found (set QmlTui_DIR or CMAKE_PREFIX_PATH to use a system install); "
        "using FetchContent (${QMLTUI_GIT_REPOSITORY} @ ${QMLTUI_GIT_TAG})")
    include(FetchContent)
    _wstui_git_shallow_for_ref("${QMLTUI_GIT_TAG}" _qmltui_git_shallow)
    FetchContent_Declare(
        qmltui
        GIT_REPOSITORY ${QMLTUI_GIT_REPOSITORY}
        GIT_TAG        ${QMLTUI_GIT_TAG}
        GIT_SHALLOW    ${_qmltui_git_shallow}
    )
    FetchContent_MakeAvailable(qmltui)
endif()

set(QMLTUI_DOCK_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(QMLTUI_DOCK_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(QMLTUI_DOCK_INSTALL OFF CACHE BOOL "" FORCE)
set(QMLTUI_DOCK_GIT_REPOSITORY "${_wstui_default_dock_url}"
    CACHE STRING "QmlTui.Dock git repository URL when fetched via FetchContent")
set(QMLTUI_DOCK_GIT_TAG "${_wstui_default_dock_ref}"
    CACHE STRING "QmlTui.Dock git branch, tag, or commit when fetched via FetchContent")

if(NOT FETCHCONTENT_SOURCE_DIR_QMLTUI_DOCK)
    find_package(QmlTuiDock 0.6 CONFIG QUIET)
endif()

if(QmlTuiDock_FOUND)
    message(STATUS "Found QmlTuiDock ${QmlTuiDock_VERSION}: ${QmlTuiDock_DIR}")
else()
    message(STATUS
        "QmlTuiDock >= 0.6 was not found (set QmlTuiDock_DIR or CMAKE_PREFIX_PATH to use a system install); "
        "using FetchContent (${QMLTUI_DOCK_GIT_REPOSITORY} @ ${QMLTUI_DOCK_GIT_TAG})")
    include(FetchContent)
    _wstui_git_shallow_for_ref("${QMLTUI_DOCK_GIT_TAG}" _qmltui_dock_git_shallow)
    FetchContent_Declare(
        qmltui_dock
        GIT_REPOSITORY ${QMLTUI_DOCK_GIT_REPOSITORY}
        GIT_TAG        ${QMLTUI_DOCK_GIT_TAG}
        GIT_SHALLOW    ${_qmltui_dock_git_shallow}
    )
    FetchContent_MakeAvailable(qmltui_dock)
endif()

function(_wstui_apply_warnings target_name)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wno-format-nonliteral)
    elseif(MSVC)
        target_compile_options(${target_name} PRIVATE /W3)
    endif()
endfunction()

function(_wstui_configure_rpath target_name)
    if(UNIX AND NOT APPLE)
        target_link_options(${target_name} PRIVATE "-Wl,--disable-new-dtags")
        set_target_properties(${target_name} PROPERTIES
            BUILD_RPATH "${WSTUI_WS_RUNTIME_DIR};\$ORIGIN;\$ORIGIN/../lib"
            INSTALL_RPATH "\$ORIGIN;\$ORIGIN/../lib"
        )
    elseif(APPLE)
        set_target_properties(${target_name} PROPERTIES
            BUILD_RPATH "${WSTUI_WS_RUNTIME_DIR};@executable_path;@executable_path/../lib"
            INSTALL_RPATH "@executable_path;@executable_path/../lib;@executable_path/../Frameworks"
        )
    endif()
endfunction()

set(WIRESHARK_TUI_CORE_SRC
    src/core/wstui_types.cpp
    src/core/capture_controller.cpp
    src/app/app_bootstrap.cpp
    src/app/follow_worker.cpp
    src/app/log_redirection.cpp
    src/runtime/terminal_callbacks.cpp
    src/runtime/wireshark_runtime.cpp
    src/services/filter_suggestion_service.cpp
    src/services/follow_stream_service.cpp
    src/services/live_capture_controller.cpp
    src/services/packet_search_controller.cpp
    src/services/settings_store.cpp
    src/services/traffic_telemetry.cpp
    src/models/file_browser_model.cpp
    src/models/filter_suggestion_model.cpp
    src/models/follow_stream_model.cpp
    src/models/interface_list_model.cpp
    src/models/packet_bytes_controller.cpp
    src/models/tui_packet_colorizer.cpp
    src/models/tui_proto_tree_model.cpp
)
set(WIRESHARK_TUI_CORE_HEADERS
    src/core/wstui_types.h
    src/core/capture_controller.h
    src/app/app_bootstrap.h
    src/app/follow_worker.h
    src/app/log_redirection.h
    src/runtime/terminal_callbacks.h
    src/runtime/wireshark_runtime.h
    src/services/filter_suggestion_service.h
    src/services/follow_stream_service.h
    src/services/live_capture_controller.h
    src/services/packet_search_controller.h
    src/services/settings_store.h
    src/services/traffic_telemetry.h
    src/models/file_browser_model.h
    src/models/filter_suggestion_model.h
    src/models/follow_stream_model.h
    src/models/interface_list_model.h
    src/models/packet_bytes_controller.h
    src/models/tui_packet_colorizer.h
    src/models/tui_proto_tree_model.h
)

if(WERROR_COMMON_FLAGS)
    set_source_files_properties(
        ${WIRESHARK_TUI_CORE_SRC}
        src/main.cpp
        src/views/activity_sparkline.cpp
        src/views/packet_bytes_view.cpp
        PROPERTIES
        COMPILE_FLAGS "${WERROR_COMMON_FLAGS}"
    )
endif()

add_library(wstui_core STATIC
    ${WIRESHARK_TUI_CORE_SRC}
    ${WIRESHARK_TUI_CORE_HEADERS}
)
set_target_properties(wstui_core PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    LINK_INTERFACE_MULTIPLICITY 2
)
_wstui_apply_warnings(wstui_core)
target_include_directories(wstui_core
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    PRIVATE
        # qmltyperegistrar emits #if __has_include(<basename.h>) for QML-registered headers.
        "${CMAKE_CURRENT_SOURCE_DIR}/src/core"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/models"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/services"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/views"
)
target_link_libraries(wstui_core PUBLIC
    Qt6::Core
    Qt6::Qml
    QmlTui::Core
    QmlTui::Controls
    QmlTui::Dock
    Wireshark::TuiBridge
)
add_dependencies(wstui_core wstui_wireshark_deps)

set(wireshark_tui_qml_args)
set(_wireshark_tui_qml_deps)
set(_wireshark_tui_qml_import_paths)
set(_wstui_export_qml_dirs)
get_target_property(qmltui_is_imported QmlTui::Core IMPORTED)
if(qmltui_is_imported)
    if(QmlTui_QML_IMPORT_PATH)
        list(APPEND _wireshark_tui_qml_import_paths "${QmlTui_QML_IMPORT_PATH}")
        list(APPEND _wstui_export_qml_dirs "${QmlTui_QML_IMPORT_PATH}")
    endif()
    list(APPEND _wireshark_tui_qml_deps
        QmlTui
        QmlTui.Controls
    )
else()
    if(QT_QML_OUTPUT_DIRECTORY)
        list(APPEND _wstui_export_qml_dirs "${QT_QML_OUTPUT_DIRECTORY}")
    endif()
    list(APPEND _wireshark_tui_qml_deps
        TARGET QmlTui::Core
        TARGET QmlTui::Controls
    )
endif()
get_target_property(qmltui_dock_is_imported QmlTui::Dock IMPORTED)
if(qmltui_dock_is_imported)
    if(QmlTuiDock_QML_IMPORT_PATH)
        list(APPEND _wireshark_tui_qml_import_paths "${QmlTuiDock_QML_IMPORT_PATH}")
        list(APPEND _wstui_export_qml_dirs "${QmlTuiDock_QML_IMPORT_PATH}")
    endif()
    list(APPEND _wireshark_tui_qml_deps
        QmlTui.Dock
    )
else()
    if(QT_QML_OUTPUT_DIRECTORY)
        list(APPEND _wstui_export_qml_dirs "${QT_QML_OUTPUT_DIRECTORY}")
    endif()
    list(APPEND _wireshark_tui_qml_deps
        TARGET QmlTuiDock
    )
endif()
if(_wireshark_tui_qml_import_paths)
    list(REMOVE_DUPLICATES _wireshark_tui_qml_import_paths)
    list(APPEND wireshark_tui_qml_args IMPORT_PATH ${_wireshark_tui_qml_import_paths})
endif()
if(_wstui_export_qml_dirs)
    list(REMOVE_DUPLICATES _wstui_export_qml_dirs)
endif()
string(JOIN "\n" _wstui_export_qml_dirs_text ${_wstui_export_qml_dirs})
file(WRITE "${CMAKE_BINARY_DIR}/wstui_qml_import_paths.txt" "${_wstui_export_qml_dirs_text}\n")

list(APPEND wireshark_tui_qml_args DEPENDENCIES ${_wireshark_tui_qml_deps})

set_source_files_properties(src/qml/Theme.qml src/qml/LayoutMetrics.qml src/qml/ShortcutRegistry.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(wstui_core
    URI WiresharkTerminal
    SOURCES
        src/core/wstui_types.h
        src/core/capture_controller.h
        src/views/activity_sparkline.cpp src/views/activity_sparkline.h
        src/views/packet_bytes_view.cpp src/views/packet_bytes_view.h
        src/models/file_browser_model.h
        src/models/filter_suggestion_model.h
        src/models/follow_stream_model.h
        src/models/interface_list_model.h
        src/models/packet_bytes_controller.h
        src/services/live_capture_controller.h
        src/services/packet_search_controller.h
        src/services/settings_store.h
        src/services/traffic_telemetry.h
    QML_FILES
        src/qml/Main.qml
        src/qml/LayoutMetrics.qml
        src/qml/ShortcutRegistry.qml
        src/qml/Theme.qml
        src/qml/components/ActionPill.qml
        src/qml/components/Box.qml
        src/qml/components/BottomBar.qml
        src/qml/components/CopyToast.qml
        src/qml/components/FilterBar.qml
        src/qml/components/FindBar.qml
        src/qml/components/GoToBar.qml
        src/qml/components/HeaderBar.qml
        src/qml/components/InterfacePicker.qml
        src/qml/panes/PacketListPane.qml
        src/qml/panes/PacketDetailsPane.qml
        src/qml/panes/PacketBytesPane.qml
        src/qml/panes/WorkspaceDock.qml
        src/qml/popups/FieldActionPopup.qml
        src/qml/popups/FileDialogLists.qml
        src/qml/popups/FileDialogPopup.qml
        src/qml/popups/FilterSuggestionsPopup.qml
        src/qml/popups/FollowStreamFooter.qml
        src/qml/popups/FollowStreamHeader.qml
        src/qml/popups/FollowStreamPopup.qml
        src/qml/popups/HelpPopup.qml
        src/qml/popups/SettingsCategoryRail.qml
        src/qml/popups/SettingsOptionsPane.qml
        src/qml/popups/SettingsPopup.qml
        src/qml/popups/UnsavedCapturePopup.qml
        src/qml/themes/Base.qml
        src/qml/themes/WiresharkDark.qml
        src/qml/themes/WiresharkLight.qml
        src/qml/themes/TerminalDefault.qml
    ${wireshark_tui_qml_args}
)

if(TARGET wstui_core_qmllint AND NOT TARGET wstui_qmllint)
    add_custom_target(wstui_qmllint DEPENDS wstui_core_qmllint)
endif()

if(qmltui_is_imported)
    if(QmlTui_QML_IMPORT_PATH)
        target_compile_definitions(wstui_core PUBLIC
            WIRESHARK_TUI_QML_IMPORT_PATH="${QmlTui_QML_IMPORT_PATH}"
        )
    endif()
else()
    if(QT_QML_OUTPUT_DIRECTORY)
        target_compile_definitions(wstui_core PUBLIC
            WIRESHARK_TUI_QML_IMPORT_PATH="${QT_QML_OUTPUT_DIRECTORY}"
        )
    endif()
endif()
if(qmltui_dock_is_imported)
    if(QmlTuiDock_QML_IMPORT_PATH
       AND NOT QmlTuiDock_QML_IMPORT_PATH STREQUAL QmlTui_QML_IMPORT_PATH)
        target_compile_definitions(wstui_core PUBLIC
            WIRESHARK_TUI_DOCK_QML_IMPORT_PATH="${QmlTuiDock_QML_IMPORT_PATH}"
        )
    endif()
elseif(qmltui_is_imported AND QT_QML_OUTPUT_DIRECTORY)
    target_compile_definitions(wstui_core PUBLIC
        WIRESHARK_TUI_DOCK_QML_IMPORT_PATH="${QT_QML_OUTPUT_DIRECTORY}"
    )
endif()
if(DEFINED QMLTUI_INSTALL_QMLDIR AND QMLTUI_INSTALL_QMLDIR)
    file(RELATIVE_PATH _tui_installed_qml_rel
        "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}"
        "${CMAKE_INSTALL_PREFIX}/${QMLTUI_INSTALL_QMLDIR}")
    target_compile_definitions(wstui_core PUBLIC
        WIRESHARK_TUI_INSTALLED_QML_REL_PATH="${_tui_installed_qml_rel}"
    )
endif()
if(WIN32)
    target_compile_definitions(wstui_core PUBLIC NOMINMAX)
endif()

# When QmlTui modules are built in-tree with BUILD_SHARED_LIBS=ON, QML module
# plugins are loaded dynamically at runtime rather than linked by wstui.
# Add build-order dependencies so targeted builds (`ninja wstui`)
# also build the runtime plugins into ${QT_QML_OUTPUT_DIRECTORY}.
foreach(_qmltui_plugin IN ITEMS QmlTuiCoreplugin QmlTuiControlsplugin QmlTuiDockplugin)
    if(TARGET ${_qmltui_plugin})
        add_dependencies(wstui_core ${_qmltui_plugin})
    endif()
endforeach()
if(UNIX AND NOT APPLE)
    if(NOT qmltui_is_imported)
        if(TARGET QmlTuiCoreplugin)
            target_link_options(QmlTuiCoreplugin PRIVATE
                "-Wl,--disable-new-dtags"
                "-Wl,-rpath,$ORIGIN/../../lib:$ORIGIN/../../run"
            )
        endif()
        if(TARGET QmlTuiControlsplugin)
            target_link_options(QmlTuiControlsplugin PRIVATE
                "-Wl,--disable-new-dtags"
                "-Wl,-rpath,$ORIGIN/../../../lib:$ORIGIN/../../../run"
            )
        endif()
    endif()
    if(NOT qmltui_dock_is_imported AND TARGET QmlTuiDockplugin)
        target_link_options(QmlTuiDockplugin PRIVATE
            "-Wl,--disable-new-dtags"
            "-Wl,-rpath,$ORIGIN/../../../lib:$ORIGIN/../../../run"
        )
    endif()
endif()

# Production executable: runtime CLI + interactive QML + --follow-worker only
# (zero Qt6::Test and zero QmlTui::Runner linkage).
set(wstui_FILES src/main.cpp)
if(WIN32 AND WSTUI_WS_WIN32_RC_FILE)
    list(APPEND wstui_FILES "${WSTUI_WS_WIN32_RC_FILE}")
endif()
# Use add_executable rather than qt_add_executable: Wireshark's Win32 .rc already embeds
# a manifest, and Qt 6.12's qt_add_executable finalizer injects a conflicting manifest
# (causing CVTRES CVT1100 on MSVC).
add_executable(wstui ${wstui_FILES})
if(MSVC AND WSTUI_WS_WIN32_RC_FILE)
    # Wireshark's generated wstui.rc embeds RT_MANIFEST (resource 1); disable CMake/MSVC's
    # automatic manifest generation to avoid CVTRES CVT1100 duplicate manifest errors.
    target_link_options(wstui PRIVATE /MANIFEST:NO)
endif()
_wstui_apply_warnings(wstui)
add_dependencies(wstui wstui_wireshark_deps)
target_link_libraries(wstui PRIVATE wstui_core wstui_coreplugin)
_wstui_configure_rpath(wstui)

install(TARGETS wstui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if(WIN32)
    set(_tui_windeployqt "${QT_WINDEPLOYQT_EXECUTABLE}")
    if(NOT _tui_windeployqt AND TARGET Qt6::qmake)
        get_target_property(_tui_qmake Qt6::qmake IMPORTED_LOCATION)
        get_filename_component(_tui_qt_bin "${_tui_qmake}" DIRECTORY)
        find_program(_tui_windeployqt NAMES windeployqt windeployqt-qt6 HINTS "${_tui_qt_bin}")
    endif()
    if(_tui_windeployqt)
        get_filename_component(_tui_qt_bin_dir "${_tui_windeployqt}" DIRECTORY)
        # Deploy Qt6Qml DLLs and Qt QML modules (e.g. QtQml) alongside wstui.exe.
        add_custom_command(TARGET wstui POST_BUILD
            COMMAND set "PATH=${_tui_qt_bin_dir};%PATH%"
            COMMAND "${_tui_windeployqt}"
                ${QT_WINDEPLOYQT_EXTRA_ARGS}
                --no-compiler-runtime
                --no-translations
                --no-opengl-sw
                --verbose 0
                $<$<BOOL:${MSVC}>:--pdb>
                --qmldir "${CMAKE_CURRENT_SOURCE_DIR}/src/qml"
                "$<TARGET_FILE:wstui>"
            COMMENT "Deploying Qt QML runtime for wstui"
        )
        install(CODE "execute_process(COMMAND
            \"${_tui_windeployqt}\"
            --no-compiler-runtime
            --no-translations
            --no-opengl-sw
            --qmldir \"${CMAKE_CURRENT_SOURCE_DIR}/src/qml\"
            \"\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/wstui.exe\")"
        )
    endif()
endif()

if(ENABLE_WIRESHARK_TUI_TESTS)
    enable_testing()
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)

    # C++ QTest unit suites (Unit label)
    if(WERROR_COMMON_FLAGS)
        set_source_files_properties(
            tests/unit/tst_wstui_units.cpp
            tests/unit/tst_wstui_integration.cpp
            PROPERTIES
            COMPILE_FLAGS "${WERROR_COMMON_FLAGS}"
        )
    endif()

    add_executable(tst_wstui_units tests/unit/tst_wstui_units.cpp)
    _wstui_apply_warnings(tst_wstui_units)
    target_link_libraries(tst_wstui_units PRIVATE wstui_core Qt6::Test)
    _wstui_configure_rpath(tst_wstui_units)
    add_test(NAME tst_wstui_units COMMAND tst_wstui_units)
    set_tests_properties(tst_wstui_units PROPERTIES TIMEOUT 30 LABELS Unit)

    add_executable(tst_wstui_integration tests/unit/tst_wstui_integration.cpp)
    _wstui_apply_warnings(tst_wstui_integration)
    target_link_libraries(tst_wstui_integration PRIVATE wstui_core Qt6::Test)
    target_compile_definitions(tst_wstui_integration PRIVATE
        WSTUI_TEST_CAPTURES_DIR="${WSTUI_WIRESHARK_SOURCE_DIR}/test/captures"
    )
    _wstui_configure_rpath(tst_wstui_integration)
    add_test(NAME tst_wstui_integration COMMAND tst_wstui_integration)
    set_tests_properties(tst_wstui_integration PROPERTIES TIMEOUT 60 LABELS Unit)
    if(WIN32)
        # Prevent QPlainTestLogger from routing piped CTest output to OutputDebugStringA on Windows.
        set_tests_properties(tst_wstui_units tst_wstui_integration PROPERTIES
            ENVIRONMENT "QT_FORCE_STDERR_LOGGING=1"
        )
    endif()

    # Test-only harness executable (--inspect/--exercise/--benchmark + QmlTui::Runner)
    set(WIRESHARK_TUI_HARNESS_SRC
        tests/harness_main.cpp
        tests/inspect_harness.cpp
        tests/inspect_harness.h
    )
    if(WERROR_COMMON_FLAGS)
        set_source_files_properties(
            tests/harness_main.cpp
            tests/inspect_harness.cpp
            PROPERTIES
            COMPILE_FLAGS "${WERROR_COMMON_FLAGS}"
        )
    endif()
    add_executable(wstui_harness ${WIRESHARK_TUI_HARNESS_SRC})
    _wstui_apply_warnings(wstui_harness)
    target_link_libraries(wstui_harness PRIVATE wstui_core wstui_coreplugin Qt6::Test)
    if(TARGET QmlTui::Runner)
        target_link_libraries(wstui_harness PRIVATE QmlTui::Runner)
    endif()
    _wstui_configure_rpath(wstui_harness)

    if(WSTUI_WS_TSHARK_FILE)
        add_test(NAME wireshark_tui_models
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_models.py"
                $<TARGET_FILE:wstui_harness> "${WSTUI_WS_TSHARK_FILE}"
                "${WSTUI_WIRESHARK_SOURCE_DIR}/test/captures")
        set_tests_properties(wireshark_tui_models PROPERTIES TIMEOUT 180 LABELS WiresharkTUI)
    endif()

    if(COMMAND qmltui_add_scenario)
        # Wrap QmlTui's scenario driver so every run starts with a clean, isolated WIRESHARK_CONFIG_DIR.
        set(_wstui_upstream_scenario_driver "${QMLTUI_RUNNER_SCENARIO_DRIVER}")
        set(_wstui_isolated_driver "${CMAKE_CURRENT_BINARY_DIR}/run_isolated_scenario.cmake")
        configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/run_isolated_scenario.cmake.in"
            "${_wstui_isolated_driver}"
            @ONLY
        )
        set(QMLTUI_RUNNER_SCENARIO_DRIVER "${_wstui_isolated_driver}")

        foreach(_scenario IN ITEMS
            navigation_and_bytes
            follow_stream
            filter_autocomplete
            settings_and_dock
            find_goto_and_actions
            sort_mark_and_stream_export
        )
            qmltui_add_scenario(
                NAME "wireshark_tui_${_scenario}" TARGET wstui_harness
                SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/tests/scenarios/${_scenario}.js"
                ARGUMENTS -r "${WSTUI_WIRESHARK_SOURCE_DIR}/test/captures/dhcp.pcap"
                COLUMNS 120 ROWS 32 LABELS WiresharkTUI
                ARTIFACT_DIR "${CMAKE_CURRENT_BINARY_DIR}/artifacts/${_scenario}"
            )
        endforeach()

        qmltui_add_scenario(
            NAME "wireshark_tui_multibuffer_and_follow_proto" TARGET wstui_harness
            SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/tests/scenarios/multibuffer_and_follow_proto.js"
            ARGUMENTS -r "${WSTUI_WIRESHARK_SOURCE_DIR}/test/captures/http-brotli.pcapng"
            COLUMNS 120 ROWS 32 LABELS WiresharkTUI
            ARTIFACT_DIR "${CMAKE_CURRENT_BINARY_DIR}/artifacts/multibuffer_and_follow_proto"
        )

        # Deterministic README demo recording (run via: ctest --test-dir build -L Demo)
        # Writes to the build directory by default so ctest never mutates git-tracked doc/assets/.
        if(WSTUI_DEMO_UPDATE_DOCS)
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
                # Gruvbox Dark (morhetz/gruvbox) terminal palette: bg,fg,ansi0..15
                --theme "282828,ebdbb2,282828,cc241d,98971a,d79921,458588,b16286,689d6a,a89984,928374,fb4934,b8bb26,fabd2f,83a598,d3869b,8ec07c,ebdbb2"
                --text-font-family "JetBrainsMono Nerd Font,JetBrains Mono,Fira Code,SF Mono,Menlo,Consolas,DejaVu Sans Mono,Liberation Mono"
                --font-size 12
                --line-height 1.12
                --quiet
                "<CAST>"
                "<CAST_STEM>.gif"
            )
        endif()
        qmltui_add_scenario(
            NAME wstui_demo TARGET wstui_harness
            SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/tests/demo.js"
            ARGUMENTS -r "${WSTUI_WIRESHARK_SOURCE_DIR}/test/captures/http-brotli.pcapng"
            COLUMNS 148 ROWS 46
            CLOCK VIRTUAL
            RECORD demo.cast
            LABELS Demo
            ARTIFACT_DIR "${CMAKE_CURRENT_BINARY_DIR}/artifacts/demo"
        )
        # Allow headroom for agg resvg GIF encoding after the virtual-clock capture completes.
        set_tests_properties(wstui_demo PROPERTIES TIMEOUT 120)
    endif()
endif()

if(WSTUI_ENABLE_COVERAGE)
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/WstuiCoverage.cmake")
    wstui_register_coverage_targets()
endif()

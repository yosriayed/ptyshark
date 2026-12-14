# SPDX-License-Identifier: GPL-2.0-or-later
# Experimental terminal UI frontend (wireshark-tui). No QtGui or QtWidgets objects are linked.

# Place fetched QmlTui DLLs/binaries alongside Wireshark's run directory (required for Windows DLL lookup).
# Must precede qt_standard_project_setup(), which otherwise defaults CMAKE_RUNTIME_OUTPUT_DIRECTORY to CMAKE_CURRENT_BINARY_DIR.
if(EXECUTABLE_OUTPUT_PATH AND NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${EXECUTABLE_OUTPUT_PATH}")
endif()
if(LIBRARY_OUTPUT_PATH AND NOT CMAKE_LIBRARY_OUTPUT_DIRECTORY)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${LIBRARY_OUTPUT_PATH}")
endif()
if(ARCHIVE_OUTPUT_PATH AND NOT CMAKE_ARCHIVE_OUTPUT_DIRECTORY)
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${ARCHIVE_OUTPUT_PATH}")
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Qml)
qt_standard_project_setup(REQUIRES 6.8)

option(ENABLE_WIRESHARK_TUI_TESTS "Enable wireshark-tui automated tests" ON)
set(QMLTUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(QMLTUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(QMLTUI_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(QMLTUI_ENABLE_IMAGE OFF CACHE BOOL "" FORCE)
set(QMLTUI_ENABLE_PRIVATE_QT OFF CACHE BOOL "" FORCE)
set(QMLTUI_ENABLE_RUNNER ${ENABLE_WIRESHARK_TUI_TESTS} CACHE BOOL "" FORCE)
set(QMLTUI_GIT_REPOSITORY "https://github.com/qmltui/qmltui.git"
    CACHE STRING "QmlTui git repository URL when fetched via FetchContent")
set(QMLTUI_GIT_TAG "main"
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
    FetchContent_Declare(
        qmltui
        GIT_REPOSITORY ${QMLTUI_GIT_REPOSITORY}
        GIT_TAG        ${QMLTUI_GIT_TAG}
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(qmltui)
endif()

set(QMLTUI_DOCK_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(QMLTUI_DOCK_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(QMLTUI_DOCK_INSTALL OFF CACHE BOOL "" FORCE)
set(QMLTUI_DOCK_GIT_REPOSITORY "https://github.com/qmltui/dock.git"
    CACHE STRING "QmlTui.Dock git repository URL when fetched via FetchContent")
set(QMLTUI_DOCK_GIT_TAG "main"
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
    FetchContent_Declare(
        qmltui_dock
        GIT_REPOSITORY ${QMLTUI_DOCK_GIT_REPOSITORY}
        GIT_TAG        ${QMLTUI_DOCK_GIT_TAG}
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(qmltui_dock)
endif()

set(WIRESHARK_TUI_NONGENERATED_SRC
    main.cpp
    wstui_types.cpp
    capture_controller.cpp
    services/filter_suggestion_service.cpp
    services/follow_stream_service.cpp
    terminal_callbacks.cpp
    models/tui_packet_colorizer.cpp
    models/tui_proto_tree_model.cpp
    "${CMAKE_SOURCE_DIR}/file.c"
    "${CMAKE_SOURCE_DIR}/fileset.c"
    "${CMAKE_SOURCE_DIR}/app/wireshark_flavor.c"
)
set(WIRESHARK_TUI_HEADERS
    wstui_types.h
    capture_controller.h
    terminal_callbacks.h
    services/filter_suggestion_service.h
    services/follow_stream_service.h
    models/tui_packet_colorizer.h
    models/tui_proto_tree_model.h
)

# Attach pure-QtCore helpers from Wireshark's ui/qt/ if qtcore_models does not
# already compile them (zero patches required to upstream Wireshark).
get_target_property(_qtcore_models_srcs qtcore_models SOURCES)
if(NOT _qtcore_models_srcs MATCHES "interface_statistics\\.cpp")
    list(APPEND WIRESHARK_TUI_NONGENERATED_SRC
        "${CMAKE_SOURCE_DIR}/ui/qt/manager/interface_statistics.cpp"
        "${CMAKE_SOURCE_DIR}/ui/qt/manager/interface_stats_worker.cpp"
    )
    list(APPEND WIRESHARK_TUI_HEADERS
        "${CMAKE_SOURCE_DIR}/ui/qt/manager/interface_statistics.h"
        "${CMAKE_SOURCE_DIR}/ui/qt/manager/interface_stats_worker.h"
    )
endif()

set(_wireshark_tui_extra_moc)
set(_wireshark_tui_needs_glib_moc FALSE)
if(NOT _qtcore_models_srcs MATCHES "glib_mainloop_on_qeventloop\\.cpp")
    list(APPEND WIRESHARK_TUI_NONGENERATED_SRC
        "${CMAKE_SOURCE_DIR}/ui/qt/glib_mainloop_on_qeventloop.cpp"
    )
    # Upstream ui/qt/glib_mainloop_on_qeventloop.h uses GMainContext/GPollFD
    # without including <glib.h> directly; run moc explicitly with -b glib.h.
    set_source_files_properties(
        "${CMAKE_SOURCE_DIR}/ui/qt/glib_mainloop_on_qeventloop.cpp"
        "${CMAKE_SOURCE_DIR}/ui/qt/glib_mainloop_on_qeventloop.h"
        PROPERTIES SKIP_AUTOMOC ON
    )
    set(_wireshark_tui_needs_glib_moc TRUE)
endif()

set_source_files_properties(
    ${WIRESHARK_TUI_NONGENERATED_SRC}
    qml/activity_sparkline.cpp
    PROPERTIES
    COMPILE_FLAGS "${WERROR_COMMON_FLAGS}"
)

set(wstui_FILES
    $<TARGET_OBJECTS:extcap_support>
    ${WIRESHARK_TUI_NONGENERATED_SRC}
    ${WIRESHARK_TUI_HEADERS}
)
set_executable_resources(wstui "Wireshark TUI")
# Use add_executable rather than qt_add_executable: set_executable_resources already embeds
# Wireshark's Win32 manifest via .rc, and Qt 6.12's qt_add_executable finalizer injects a
# conflicting manifest (causing CVTRES CVT1100 on MSVC).
add_executable(wstui
    ${wstui_FILES}
)
set_extra_executable_properties(wstui "Executables")
target_include_directories(wstui PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/qml"
    "${CMAKE_SOURCE_DIR}"
    "${CMAKE_BINARY_DIR}"
    "${CMAKE_SOURCE_DIR}/ui/qt"
)
target_link_libraries(wstui PRIVATE
    Qt6::Core Qt6::Qml QmlTui::Core QmlTui::Controls QmlTui::Dock qtcore_models
    ui capchild caputils iface_monitor wiretap epan wsutil
    ${APPLE_CORE_FOUNDATION_LIBRARY}
    ${APPLE_SYSTEM_CONFIGURATION_LIBRARY}
    ${SOCKET_LIBRARY}
)
if(_wireshark_tui_needs_glib_moc)
    qt_wrap_cpp(_wireshark_tui_extra_moc
        "${CMAKE_SOURCE_DIR}/ui/qt/glib_mainloop_on_qeventloop.h"
        TARGET wstui
        OPTIONS -b glib.h
    )
    target_sources(wstui PRIVATE ${_wireshark_tui_extra_moc})
endif()
set(wireshark_tui_qml_args)
set(_wireshark_tui_qml_deps)
set(_wireshark_tui_qml_import_paths)
get_target_property(qmltui_is_imported QmlTui::Core IMPORTED)
if(qmltui_is_imported)
    if(QmlTui_QML_IMPORT_PATH)
        list(APPEND _wireshark_tui_qml_import_paths "${QmlTui_QML_IMPORT_PATH}")
    endif()
    list(APPEND _wireshark_tui_qml_deps
        QmlTui
        QmlTui.Controls
    )
else()
    list(APPEND _wireshark_tui_qml_deps
        TARGET QmlTui::Core
        TARGET QmlTui::Controls
    )
endif()
get_target_property(qmltui_dock_is_imported QmlTui::Dock IMPORTED)
if(qmltui_dock_is_imported)
    if(QmlTuiDock_QML_IMPORT_PATH)
        list(APPEND _wireshark_tui_qml_import_paths "${QmlTuiDock_QML_IMPORT_PATH}")
    endif()
    list(APPEND _wireshark_tui_qml_deps
        QmlTui.Dock
    )
else()
    list(APPEND _wireshark_tui_qml_deps
        TARGET QmlTuiDock
    )
endif()
if(_wireshark_tui_qml_import_paths)
    list(REMOVE_DUPLICATES _wireshark_tui_qml_import_paths)
    list(APPEND wireshark_tui_qml_args IMPORT_PATH ${_wireshark_tui_qml_import_paths})
endif()
list(APPEND wireshark_tui_qml_args DEPENDENCIES ${_wireshark_tui_qml_deps})

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(qml/themes/Base.qml PROPERTIES QT_QML_INTERNAL_TYPE TRUE)
qt_add_qml_module(wstui
    URI WiresharkTerminal
    SOURCES
        wstui_types.h
        qml/activity_sparkline.cpp qml/activity_sparkline.h
        capture_controller.h
    QML_FILES
        qml/Main.qml
        qml/Box.qml
        qml/HeaderBar.qml
        qml/FilterBar.qml
        qml/BottomBar.qml
        qml/InterfacePicker.qml
        qml/SettingsPopup.qml
        qml/FilterSuggestionsPopup.qml
        qml/FollowStreamPopup.qml
        qml/Theme.qml
        qml/themes/Base.qml
        qml/themes/WiresharkDark.qml
        qml/themes/WiresharkLight.qml
        qml/themes/TerminalDefault.qml
    ${wireshark_tui_qml_args}
)
if(qmltui_is_imported)
    if(QmlTui_QML_IMPORT_PATH)
        target_compile_definitions(wstui PRIVATE
            WIRESHARK_TUI_QML_IMPORT_PATH="${QmlTui_QML_IMPORT_PATH}"
        )
    endif()
else()
    if(QT_QML_OUTPUT_DIRECTORY)
        target_compile_definitions(wstui PRIVATE
            WIRESHARK_TUI_QML_IMPORT_PATH="${QT_QML_OUTPUT_DIRECTORY}"
        )
    endif()
endif()
if(qmltui_dock_is_imported)
    if(QmlTuiDock_QML_IMPORT_PATH
       AND NOT QmlTuiDock_QML_IMPORT_PATH STREQUAL QmlTui_QML_IMPORT_PATH)
        target_compile_definitions(wstui PRIVATE
            WIRESHARK_TUI_DOCK_QML_IMPORT_PATH="${QmlTuiDock_QML_IMPORT_PATH}"
        )
    endif()
elseif(qmltui_is_imported AND QT_QML_OUTPUT_DIRECTORY)
    target_compile_definitions(wstui PRIVATE
        WIRESHARK_TUI_DOCK_QML_IMPORT_PATH="${QT_QML_OUTPUT_DIRECTORY}"
    )
endif()
# When QmlTui modules are built in-tree with BUILD_SHARED_LIBS=ON, QML module
# plugins are loaded dynamically at runtime rather than linked by wstui.
# Add build-order dependencies so targeted builds (`ninja wstui`)
# also build the runtime plugins into ${QT_QML_OUTPUT_DIRECTORY}.
foreach(_qmltui_plugin IN ITEMS QmlTuiCoreplugin QmlTuiControlsplugin QmlTuiDockplugin)
    if(TARGET ${_qmltui_plugin})
        add_dependencies(wstui ${_qmltui_plugin})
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
if(DEFINED QMLTUI_INSTALL_QMLDIR AND QMLTUI_INSTALL_QMLDIR)
    file(RELATIVE_PATH _tui_installed_qml_rel
        "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}"
        "${CMAKE_INSTALL_PREFIX}/${QMLTUI_INSTALL_QMLDIR}")
    target_compile_definitions(wstui PRIVATE
        WIRESHARK_TUI_INSTALLED_QML_REL_PATH="${_tui_installed_qml_rel}"
    )
endif()
if(TARGET QmlTui::Runner)
    target_link_libraries(wstui PRIVATE QmlTui::Runner)
endif()
if(TARGET copy_data_files)
    add_dependencies(wstui copy_data_files)
endif()

# Allow wstui to run cleanly both from build/run/ and from relocatable
# <prefix>/bin/ + <prefix>/lib/ bundles. On Linux, --disable-new-dtags emits
# transitive DT_RPATH so dlopen()'d QML plugins and bundled libs resolve via
# $ORIGIN/../lib even on systems without patchelf.
if(UNIX AND NOT APPLE)
    target_link_options(wstui PRIVATE
        "-Wl,--disable-new-dtags"
        "-Wl,-rpath,$ORIGIN:$ORIGIN/../lib"
    )
    if(TARGET dumpcap)
        target_link_options(dumpcap PRIVATE
            "-Wl,--disable-new-dtags"
            "-Wl,-rpath,$ORIGIN:$ORIGIN/../lib"
        )
    endif()
elseif(APPLE)
    set_target_properties(wstui PROPERTIES
        INSTALL_RPATH "@executable_path;@executable_path/../lib;@executable_path/../Frameworks"
    )
endif()

install(TARGETS wstui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

if(WIN32)
    target_compile_definitions(wstui PRIVATE NOMINMAX)
    set(_tui_windeployqt "${QT_WINDEPLOYQT_EXECUTABLE}")
    if(NOT _tui_windeployqt AND DEFINED WINDEPLOYQT_EXECUTABLE)
        set(_tui_windeployqt "${WINDEPLOYQT_EXECUTABLE}")
    endif()
    if(NOT _tui_windeployqt AND TARGET Qt6::qmake)
        get_target_property(_tui_qmake Qt6::qmake IMPORTED_LOCATION)
        get_filename_component(_tui_qt_bin "${_tui_qmake}" DIRECTORY)
        find_program(_tui_windeployqt NAMES windeployqt windeployqt-qt6 HINTS "${_tui_qt_bin}")
    endif()
    if(_tui_windeployqt)
        get_filename_component(_tui_qt_bin_dir "${_tui_windeployqt}" DIRECTORY)
        # Deploy Qt6Qml DLLs and Qt QML modules (e.g. QtQml) alongside wstui.exe.
        # Runs as POST_BUILD so building only wstui (e.g. from Qt Creator) works
        # standalone; copy_qt_dlls / copy_stratoshark_qt_dlls are ordered after
        # wstui so parallel builds do not race on shared Qt DLLs in run/.
        add_custom_command(TARGET wstui POST_BUILD
            COMMAND set "PATH=${_tui_qt_bin_dir};%PATH%"
            COMMAND "${_tui_windeployqt}"
                ${QT_WINDEPLOYQT_EXTRA_ARGS}
                --no-compiler-runtime
                --no-translations
                --no-opengl-sw
                --verbose 0
                $<$<BOOL:${MSVC}>:--pdb>
                --qmldir "${CMAKE_CURRENT_SOURCE_DIR}/qml"
                "$<TARGET_FILE:wstui>"
            COMMENT "Deploying Qt QML runtime for wstui"
        )
        if(TARGET copy_qt_dlls)
            add_dependencies(copy_qt_dlls wstui)
        endif()
        if(TARGET copy_stratoshark_qt_dlls)
            add_dependencies(copy_stratoshark_qt_dlls wstui)
        endif()
        install(CODE "execute_process(COMMAND
            \"${_tui_windeployqt}\"
            --no-compiler-runtime
            --no-translations
            --no-opengl-sw
            --qmldir \"${CMAKE_CURRENT_SOURCE_DIR}/qml\"
            \"\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/wstui.exe\")"
        )
    endif()
endif()

if(ENABLE_WIRESHARK_TUI_TESTS)
    enable_testing()
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    target_link_libraries(wstui PRIVATE Qt6::Test)
    target_compile_definitions(wstui PRIVATE QMLTUI_MODEL_TESTS)
    if(TARGET tshark)
        add_test(NAME wireshark_tui_models
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_models.py"
                $<TARGET_FILE:wstui> $<TARGET_FILE:tshark> "${CMAKE_SOURCE_DIR}/test/captures")
        set_tests_properties(wireshark_tui_models PROPERTIES TIMEOUT 180 LABELS WiresharkTUI)
    endif()
    if(COMMAND qmltui_add_scenario)
        qmltui_add_scenario(
            NAME wireshark_tui_workflow TARGET wstui
            SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/tests/workflow.js"
            ARGUMENTS -r "${CMAKE_SOURCE_DIR}/test/captures/dhcp.pcap"
            COLUMNS 120 ROWS 32 LABELS WiresharkTUI
            ARTIFACT_DIR "${CMAKE_CURRENT_BINARY_DIR}/artifacts/workflow"
        )
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-profile")
        set_tests_properties(wireshark_tui_workflow PROPERTIES
            ENVIRONMENT "WIRESHARK_CONFIG_DIR=${CMAKE_CURRENT_BINARY_DIR}/test-profile")

        # Deterministic README demo recording (run via: ctest --test-dir build/wireshark-tui -L Demo)
        set(QMLTUI_RECORD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/doc/assets")
        file(MAKE_DIRECTORY "${QMLTUI_RECORD_DIR}")
        find_program(QMLTUI_AGG_EXECUTABLE NAMES agg HINTS "$ENV{HOME}/.cargo/bin")
        if(QMLTUI_AGG_EXECUTABLE)
            set(QMLTUI_RECORD_POST_COMMAND
                "${QMLTUI_AGG_EXECUTABLE}"
                --renderer resvg
                --theme "0d1117,c9d1d9,0d1117,ff7b72,2cde85,f9c74f,58a6ff,d2a8ff,39c5cf,c9d1d9,484f58,ffa198,00ff66,fbbf24,79c0ff,e2c5ff,56d4dd,f0f6fc"
                --text-font-family "JetBrainsMono Nerd Font,JetBrains Mono,Fira Code,SF Mono,Menlo,Consolas,DejaVu Sans Mono,Liberation Mono"
                --font-size 16
                --line-height 1.12
                --quiet
                "<CAST>"
                "<CAST_STEM>.gif"
            )
        endif()
        qmltui_add_scenario(
            NAME wstui_demo TARGET wstui
            SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/tests/demo.js"
            ARGUMENTS -r "${CMAKE_SOURCE_DIR}/test/captures/http-brotli.pcapng"
            COLUMNS 148 ROWS 46
            CLOCK VIRTUAL
            RECORD demo.cast
            LABELS Demo
            ARTIFACT_DIR "${CMAKE_CURRENT_BINARY_DIR}/artifacts/demo"
        )
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/demo-profile")
        set_tests_properties(wstui_demo PROPERTIES
            ENVIRONMENT "WIRESHARK_CONFIG_DIR=${CMAKE_CURRENT_BINARY_DIR}/demo-profile")
    endif()
endif()

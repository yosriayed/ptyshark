# SPDX-License-Identifier: GPL-2.0-or-later
#
# Out-of-tree CMake hook for building wireshark-tui against an unmodified
# upstream Wireshark source tree (requiring Commit 1 / qtcore_models):
#
#   cmake -S <wireshark-src> -B <build-dir> -G Ninja \
#         -DBUILD_wireshark=OFF -DBUILD_stratoshark=OFF \
#         -DCMAKE_PROJECT_INCLUDE=<wireshark-tui>/cmake/wireshark-hook.cmake
#   cmake --build <build-dir> --target wstui

# CMAKE_PROJECT_INCLUDE runs for every project() call (including FetchContent
# subprojects such as QmlTui). Only attach once, for Wireshark's top-level project.
if(NOT CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    return()
endif()

# Find Qt6 in Wireshark's top-level directory scope so Qt 6.8's deferred QML
# finalizers (evaluated at CMakeLists.txt:DEFERRED) see QT_CMAKE_EXPORT_NAMESPACE
# ("Qt6") and Qt6::qmltyperegistrar even when BUILD_wireshark=OFF.
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Qml)

# Mirror Wireshark's /usr/local/opt/gettext check for Apple Silicon Homebrew.
if(APPLE AND EXISTS /opt/homebrew/opt/gettext/include)
    include_directories(SYSTEM /opt/homebrew/opt/gettext/include)
    link_directories(/opt/homebrew/opt/gettext/lib)
endif()

set(WIRESHARK_TUI_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/.."
    CACHE PATH "Path to the out-of-tree wireshark-tui source directory")

set_property(GLOBAL PROPERTY _WIRESHARK_TUI_ATTACHED FALSE)

function(_wireshark_tui_on_cpack _var _access _value _list_file _stack)
    if(NOT _access STREQUAL "MODIFIED_ACCESS")
        return()
    endif()
    get_property(_attached GLOBAL PROPERTY _WIRESHARK_TUI_ATTACHED)
    if(_attached)
        return()
    endif()
    set_property(GLOBAL PROPERTY _WIRESHARK_TUI_ATTACHED TRUE)

    # Upstream wsutil/CMakeLists.txt links GCrypt::GCrypt to wsutil (not
    # wsutil-objs), which misses <gcrypt.h> on Apple Silicon Homebrew where
    # /opt/homebrew/include is not a default compiler system include path.
    if(TARGET wsutil-objs AND TARGET GCrypt::GCrypt)
        target_link_libraries(wsutil-objs PRIVATE GCrypt::GCrypt)
    endif()

    # In headless builds (-DBUILD_wireshark=OFF -DBUILD_stratoshark=OFF),
    # Wireshark's top-level CMakeLists.txt skips ui/qt/models. Add it here;
    # ui/qt/models/CMakeLists.txt finds Qt6::Core on its own (no QtGui/QtWidgets).
    if(NOT TARGET qtcore_models)
        add_subdirectory(
            "${CMAKE_SOURCE_DIR}/ui/qt/models"
            "${CMAKE_BINARY_DIR}/ui/qt/models"
        )
    endif()

    add_subdirectory(
        "${WIRESHARK_TUI_SOURCE_DIR}"
        "${CMAKE_BINARY_DIR}/wireshark-tui"
    )
endfunction()

# ConfigCPack.cmake is included at the very end of Wireshark's top-level
# CMakeLists.txt on all platforms, after every target (epan, wiretap, wsutil,
# ui, capchild, caputils, iface_monitor, extcap_support, tshark, dumpcap) and
# helper macro is defined. Unlike cmake_language(DEFER), variable_watch runs
# synchronously during configure so add_subdirectory() and FetchContent work.
variable_watch(CPACK_PACKAGE_NAME _wireshark_tui_on_cpack)

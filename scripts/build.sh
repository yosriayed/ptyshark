#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Standalone headless build helper for ptyshark against a Wireshark source
# tree providing the Qt6::Core-only ui/qt/core/CMakeLists.txt target.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TUI_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
if [[ "${1:-}" == -* ]]; then
    echo "Usage: $0 [wireshark_src] [build_dir] [extra CMake args...]" >&2
    echo "Error: positional argument 1 looks like a flag ('${1}'); pass '' for default wireshark_src." >&2
    exit 2
fi
if [[ "${2:-}" == -* ]]; then
    echo "Usage: $0 [wireshark_src] [build_dir] [extra CMake args...]" >&2
    echo "Error: positional argument 2 looks like a flag ('${2}'); pass '' for default build_dir." >&2
    exit 2
fi
WIRESHARK_SRC="${1:-${WIRESHARK_SRC:-}}"
BUILD_DIR="${2:-${BUILD_DIR:-${TUI_DIR}/build}}"

shift $(( $# >= 2 ? 2 : $# ))

# Load pinned defaults from versions.env without overriding caller env vars.
_caller_ws_url="${WIRESHARK_GIT_URL:-}"
_caller_ws_ref="${WIRESHARK_GIT_REF:-}"
_caller_qt_url="${QMLTUI_GIT_REPOSITORY:-${QMLTUI_GIT_URL:-}}"
_caller_qt_ref="${QMLTUI_GIT_TAG:-${QMLTUI_GIT_REF:-}}"
_caller_dock_url="${QMLTUI_DOCK_GIT_REPOSITORY:-${QMLTUI_DOCK_GIT_URL:-}}"
_caller_dock_ref="${QMLTUI_DOCK_GIT_TAG:-${QMLTUI_DOCK_GIT_REF:-}}"
_caller_ptyview_url="${QMLTUI_PTYVIEW_GIT_REPOSITORY:-${QMLTUI_PTYVIEW_GIT_URL:-}}"
_caller_ptyview_ref="${QMLTUI_PTYVIEW_GIT_TAG:-${QMLTUI_PTYVIEW_GIT_REF:-}}"

# shellcheck source=../versions.env
. "${TUI_DIR}/versions.env"

WIRESHARK_GIT_URL="${_caller_ws_url:-${WIRESHARK_GIT_URL}}"
WIRESHARK_GIT_REF="${_caller_ws_ref:-${WIRESHARK_GIT_REF}}"
QMLTUI_GIT_REPOSITORY="${_caller_qt_url:-${QMLTUI_GIT_URL}}"
QMLTUI_GIT_TAG="${_caller_qt_ref:-${QMLTUI_GIT_REF}}"
QMLTUI_DOCK_GIT_REPOSITORY="${_caller_dock_url:-${QMLTUI_DOCK_GIT_URL}}"
QMLTUI_DOCK_GIT_TAG="${_caller_dock_ref:-${QMLTUI_DOCK_GIT_REF}}"
QMLTUI_PTYVIEW_GIT_REPOSITORY="${_caller_ptyview_url:-${QMLTUI_PTYVIEW_GIT_URL}}"
QMLTUI_PTYVIEW_GIT_TAG="${_caller_ptyview_ref:-${QMLTUI_PTYVIEW_GIT_REF}}"

USE_LOCAL_SIBLINGS="${PTYSHARK_USE_LOCAL_SIBLINGS:-1}"

if [[ -n "${WIRESHARK_SRC}" ]]; then
    if [[ ! -f "${WIRESHARK_SRC}/CMakeLists.txt" ]]; then
        echo "Error: Wireshark source directory not found: ${WIRESHARK_SRC}" >&2
        exit 1
    fi
elif [[ "${USE_LOCAL_SIBLINGS}" == "1" && -f "${TUI_DIR}/../wireshark/CMakeLists.txt" ]]; then
    WIRESHARK_SRC="${TUI_DIR}/../wireshark"
else
    # Always default auto-clones into the build tree (never dirtying the source tree).
    WIRESHARK_SRC="${BUILD_DIR}/_deps/wireshark-src"
    if [[ ! -f "${WIRESHARK_SRC}/CMakeLists.txt" ]]; then
        echo "==> Fetching Wireshark (${WIRESHARK_GIT_URL} @ ${WIRESHARK_GIT_REF}) into ${WIRESHARK_SRC}..."
        "${SCRIPT_DIR}/checkout_repo.sh" "${WIRESHARK_GIT_URL}" "${WIRESHARK_GIT_REF}" "${WIRESHARK_SRC}"
    fi
fi

# Fail early with a clear message if BUILD_DIR belongs to a different CMake source root.
if [[ -f "${BUILD_DIR}/CMakeCache.txt" ]]; then
    cached_src="$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' "${BUILD_DIR}/CMakeCache.txt" | head -n 1)"
    if [[ -n "${cached_src}" && "${cached_src}" != "${TUI_DIR}" ]]; then
        echo "Error: ${BUILD_DIR} was configured for a different CMake source root (${cached_src}, expected ${TUI_DIR})." >&2
        echo "Remove \"${BUILD_DIR}\" or pass a different build directory." >&2
        exit 1
    fi
fi

CMAKE_USE_SIBLINGS="OFF"
if [[ "${USE_LOCAL_SIBLINGS}" == "1" ]]; then
    CMAKE_USE_SIBLINGS="ON"
fi

EXTRA_CMAKE_ARGS=(
    "-DWIRESHARK_SOURCE_DIR=${WIRESHARK_SRC}"
    "-DPTYSHARK_USE_LOCAL_SIBLINGS=${CMAKE_USE_SIBLINGS}"
    "-DQMLTUI_GIT_REPOSITORY=${QMLTUI_GIT_REPOSITORY}"
    "-DQMLTUI_GIT_TAG=${QMLTUI_GIT_TAG}"
    "-DQMLTUI_DOCK_GIT_REPOSITORY=${QMLTUI_DOCK_GIT_REPOSITORY}"
    "-DQMLTUI_DOCK_GIT_TAG=${QMLTUI_DOCK_GIT_TAG}"
    "-DQMLTUI_PTYVIEW_GIT_REPOSITORY=${QMLTUI_PTYVIEW_GIT_REPOSITORY}"
    "-DQMLTUI_PTYVIEW_GIT_TAG=${QMLTUI_PTYVIEW_GIT_TAG}"
)

# If sibling local QmlTui checkouts exist and caller didn't override (and not disabled for release packaging), use them.
if [[ "${USE_LOCAL_SIBLINGS}" == "1" ]]; then
    if [[ -z "${QmlTui_DIR:-}" && -z "${QMLTUI_DIR:-}" && -d "${TUI_DIR}/../qmltui/qmltui" ]]; then
        EXTRA_CMAKE_ARGS+=("-DFETCHCONTENT_SOURCE_DIR_QMLTUI=${TUI_DIR}/../qmltui/qmltui")
    fi
    if [[ -z "${QmlTuiDock_DIR:-}" && -d "${TUI_DIR}/../qmltui/dock" ]]; then
        EXTRA_CMAKE_ARGS+=("-DFETCHCONTENT_SOURCE_DIR_QMLTUI_DOCK=${TUI_DIR}/../qmltui/dock")
    fi
    if [[ -z "${QmlTuiPtyView_DIR:-}" && -d "${TUI_DIR}/../qmltui/ptyview" ]]; then
        EXTRA_CMAKE_ARGS+=("-DFETCHCONTENT_SOURCE_DIR_QMLTUI_PTYVIEW=${TUI_DIR}/../qmltui/ptyview")
    fi
fi

BUILD_TESTS="${BUILD_TESTS:-ON}"
BUILD_TSHARK="${BUILD_TSHARK:-${BUILD_TESTS}}"

cmake -S "${TUI_DIR}" -B "${BUILD_DIR}" -G Ninja \
    -DCMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE:-RelWithDebInfo}" \
    -DCMAKE_EXPORT_COMPILE_COMMANDS="${CMAKE_EXPORT_COMPILE_COMMANDS:-ON}" \
    -DENABLE_PTYSHARK_TESTS="${BUILD_TESTS}" \
    -DPTYSHARK_BUILD_TSHARK="${BUILD_TSHARK}" \
    "${EXTRA_CMAKE_ARGS[@]}" \
    ${1+"$@"}

TARGETS=(ptyshark)
if [[ "${BUILD_TESTS}" == "ON" ]]; then
    TARGETS+=(ptyshark_harness tst_ptyshark_units tst_ptyshark_integration)
    if cmake --build "${BUILD_DIR}" --target help 2>/dev/null | grep -qE '(^|[[:space:]])ptyshark_qmllint(:|[[:space:]]|$)'; then
        TARGETS+=(ptyshark_qmllint)
    fi
fi
cmake --build "${BUILD_DIR}" --target "${TARGETS[@]}"

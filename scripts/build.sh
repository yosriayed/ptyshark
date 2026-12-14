#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Out-of-tree headless build helper for wireshark-tui against an unmodified
# Wireshark source tree (with qtcore_models).
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TUI_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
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

# shellcheck source=../versions.env
. "${TUI_DIR}/versions.env"

WIRESHARK_GIT_URL="${_caller_ws_url:-${WIRESHARK_GIT_URL}}"
WIRESHARK_GIT_REF="${_caller_ws_ref:-${WIRESHARK_GIT_REF}}"
QMLTUI_GIT_REPOSITORY="${_caller_qt_url:-${QMLTUI_GIT_URL}}"
QMLTUI_GIT_TAG="${_caller_qt_ref:-${QMLTUI_GIT_REF}}"
QMLTUI_DOCK_GIT_REPOSITORY="${_caller_dock_url:-${QMLTUI_DOCK_GIT_URL}}"
QMLTUI_DOCK_GIT_TAG="${_caller_dock_ref:-${QMLTUI_DOCK_GIT_REF}}"

USE_LOCAL_SIBLINGS="${WSTUI_USE_LOCAL_SIBLINGS:-1}"

if [[ -n "${WIRESHARK_SRC}" ]]; then
    if [[ ! -f "${WIRESHARK_SRC}/CMakeLists.txt" ]]; then
        echo "Error: Wireshark source directory not found: ${WIRESHARK_SRC}" >&2
        exit 1
    fi
elif [[ "${USE_LOCAL_SIBLINGS}" == "1" && -f "${TUI_DIR}/../wireshark/CMakeLists.txt" ]]; then
    WIRESHARK_SRC="${TUI_DIR}/../wireshark"
elif [[ -f "${TUI_DIR}/third_party/wireshark/CMakeLists.txt" ]]; then
    WIRESHARK_SRC="${TUI_DIR}/third_party/wireshark"
else
    WIRESHARK_SRC="${TUI_DIR}/third_party/wireshark"
    echo "==> Fetching Wireshark (${WIRESHARK_GIT_URL} @ ${WIRESHARK_GIT_REF}) into ${WIRESHARK_SRC}..."
    "${SCRIPT_DIR}/checkout_repo.sh" "${WIRESHARK_GIT_URL}" "${WIRESHARK_GIT_REF}" "${WIRESHARK_SRC}"
fi

EXTRA_CMAKE_ARGS=(
    "-DQMLTUI_GIT_REPOSITORY=${QMLTUI_GIT_REPOSITORY}"
    "-DQMLTUI_GIT_TAG=${QMLTUI_GIT_TAG}"
    "-DQMLTUI_DOCK_GIT_REPOSITORY=${QMLTUI_DOCK_GIT_REPOSITORY}"
    "-DQMLTUI_DOCK_GIT_TAG=${QMLTUI_DOCK_GIT_TAG}"
)

# On macOS, build flat run/wstui, run/dumpcap, run/share/wireshark layout
# instead of Wireshark.app unless the caller explicitly overrides it.
if [[ "$(uname -s)" == "Darwin" ]]; then
    EXTRA_CMAKE_ARGS+=("-DENABLE_APPLICATION_BUNDLE=OFF")
fi

# If sibling local QmlTui checkouts exist and caller didn't override (and not disabled for release packaging), use them.
if [[ "${USE_LOCAL_SIBLINGS}" == "1" ]]; then
    if [[ -z "${QmlTui_DIR:-}" && -z "${QMLTUI_DIR:-}" && -d "${TUI_DIR}/../qmltui/qmltui" ]]; then
        EXTRA_CMAKE_ARGS+=("-DFETCHCONTENT_SOURCE_DIR_QMLTUI=${TUI_DIR}/../qmltui/qmltui")
    fi
    if [[ -z "${QmlTuiDock_DIR:-}" && -d "${TUI_DIR}/../qmltui/dock" ]]; then
        EXTRA_CMAKE_ARGS+=("-DFETCHCONTENT_SOURCE_DIR_QMLTUI_DOCK=${TUI_DIR}/../qmltui/dock")
    fi
fi

BUILD_TSHARK="${BUILD_TSHARK:-ON}"
BUILD_TESTS="${BUILD_TESTS:-ON}"

cmake -S "${WIRESHARK_SRC}" -B "${BUILD_DIR}" -G Ninja \
    -DCMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE:-RelWithDebInfo}" \
    -DCMAKE_EXPORT_COMPILE_COMMANDS="${CMAKE_EXPORT_COMPILE_COMMANDS:-ON}" \
    -DENABLE_WIRESHARK_TUI_TESTS="${BUILD_TESTS}" \
    -DBUILD_wireshark=OFF \
    -DBUILD_stratoshark=OFF \
    -DBUILD_tshark="${BUILD_TSHARK}" \
    -DBUILD_dumpcap=ON \
    -DBUILD_rawshark=OFF \
    -DBUILD_sharkd=OFF \
    -DBUILD_editcap=OFF \
    -DBUILD_capinfos=OFF \
    -DBUILD_captype=OFF \
    -DBUILD_mergecap=OFF \
    -DBUILD_reordercap=OFF \
    -DBUILD_text2pcap=OFF \
    -DBUILD_dftest=OFF \
    -DBUILD_randpkt=OFF \
    -DBUILD_androiddump=OFF \
    -DBUILD_sshdump=OFF \
    -DBUILD_ciscodump=OFF \
    -DBUILD_dpauxmon=OFF \
    -DBUILD_randpktdump=OFF \
    -DBUILD_sdjournal=OFF \
    -DBUILD_udpdump=OFF \
    -DBUILD_wifidump=OFF \
    -DBUILD_etwdump=OFF \
    -DCMAKE_PROJECT_INCLUDE="${TUI_DIR}/cmake/wireshark-hook.cmake" \
    "${EXTRA_CMAKE_ARGS[@]}" \
    ${1+"$@"}

TARGETS=(wstui dumpcap)
if [[ "${BUILD_TSHARK}" == "ON" ]]; then
    TARGETS+=(tshark)
fi
if [[ "${BUILD_TESTS}" == "ON" ]]; then
    TARGETS+=(wstui_harness wstui_qmllint tst_wstui_units tst_wstui_integration)
fi
cmake --build "${BUILD_DIR}" --target "${TARGETS[@]}"

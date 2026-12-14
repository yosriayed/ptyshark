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

if [[ -n "${WIRESHARK_SRC}" ]]; then
    if [[ ! -f "${WIRESHARK_SRC}/CMakeLists.txt" ]]; then
        echo "Error: Wireshark source directory not found: ${WIRESHARK_SRC}" >&2
        exit 1
    fi
elif [[ -f "${TUI_DIR}/../wireshark/CMakeLists.txt" ]]; then
    WIRESHARK_SRC="${TUI_DIR}/../wireshark"
elif [[ -f "${TUI_DIR}/third_party/wireshark/CMakeLists.txt" ]]; then
    WIRESHARK_SRC="${TUI_DIR}/third_party/wireshark"
else
    # Auto-fetch shallow Wireshark checkout from versions.env (gitignored).
    # shellcheck source=../versions.env
    . "${TUI_DIR}/versions.env"
    WIRESHARK_SRC="${TUI_DIR}/third_party/wireshark"
    mkdir -p "${TUI_DIR}/third_party"
    echo "==> Fetching Wireshark (${WIRESHARK_GIT_URL} @ ${WIRESHARK_GIT_REF}) into ${WIRESHARK_SRC}..."
    if ! git clone --depth 1 --branch "${WIRESHARK_GIT_REF}" "${WIRESHARK_GIT_URL}" "${WIRESHARK_SRC}" 2>/dev/null; then
        rm -rf "${WIRESHARK_SRC}"
        git init "${WIRESHARK_SRC}"
        git -C "${WIRESHARK_SRC}" remote add origin "${WIRESHARK_GIT_URL}"
        git -C "${WIRESHARK_SRC}" fetch --depth 1 origin "${WIRESHARK_GIT_REF}"
        git -C "${WIRESHARK_SRC}" checkout --detach FETCH_HEAD
    fi
fi

EXTRA_CMAKE_ARGS=()
# On macOS, build flat run/wstui, run/dumpcap, run/share/wireshark layout
# instead of Wireshark.app unless the caller explicitly overrides it.
if [[ "$(uname -s)" == "Darwin" ]]; then
    EXTRA_CMAKE_ARGS+=("-DENABLE_APPLICATION_BUNDLE=OFF")
fi
# If sibling local QmlTui checkouts exist and caller didn't override, use them.
if [[ -z "${QMLTUI_DIR:-}" && -d "${TUI_DIR}/../qmltui/qmltui" ]]; then
    EXTRA_CMAKE_ARGS+=("-DFETCHCONTENT_SOURCE_DIR_QMLTUI=${TUI_DIR}/../qmltui/qmltui")
fi
if [[ -z "${QmlTuiDock_DIR:-}" && -d "${TUI_DIR}/../qmltui/dock" ]]; then
    EXTRA_CMAKE_ARGS+=("-DFETCHCONTENT_SOURCE_DIR_QMLTUI_DOCK=${TUI_DIR}/../qmltui/dock")
fi

BUILD_TSHARK="${BUILD_TSHARK:-ON}"

cmake -S "${WIRESHARK_SRC}" -B "${BUILD_DIR}" -G Ninja \
    -DCMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE:-RelWithDebInfo}" \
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
    ${EXTRA_CMAKE_ARGS[@]+"${EXTRA_CMAKE_ARGS[@]}"} \
    ${1+"$@"}

TARGETS=(wstui dumpcap)
if [[ "${BUILD_TSHARK}" == "ON" ]]; then
    TARGETS+=(tshark)
fi
cmake --build "${BUILD_DIR}" --target "${TARGETS[@]}"

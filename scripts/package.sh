#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build and package a relocatable, self-contained ptyshark release bundle (.tar.gz)
# plus SHA256SUMS on Linux and macOS.
#
# Usage:
#   ./scripts/package.sh [wireshark_src] [build_dir] [dist_dir] [version]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TUI_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
WIRESHARK_SRC="${1:-${WIRESHARK_SRC:-}}"
BUILD_DIR="${2:-${BUILD_DIR:-${TUI_DIR}/build-release}}"
DIST_DIR="${3:-${DIST_DIR:-${TUI_DIR}/dist}}"
VERSION="${4:-${VERSION:-dev}}"

OS_RAW="$(uname -s)"
ARCH_RAW="$(uname -m)"
case "${OS_RAW}" in
    Linux)  OS="linux" ;;
    Darwin) OS="darwin" ;;
    *) echo "Unsupported OS for package.sh: ${OS_RAW}" >&2; exit 1 ;;
esac
case "${ARCH_RAW}" in
    x86_64|amd64)  ARCH="x86_64" ;;
    aarch64|arm64) ARCH="arm64" ;;
    *) echo "Unsupported arch: ${ARCH_RAW}" >&2; exit 1 ;;
esac

if ! command -v python3 >/dev/null 2>&1; then
    echo "Error: python3 is required to package ptyshark release bundles." >&2
    exit 1
fi

if [[ "${OS}" == "linux" ]] && ! command -v patchelf >/dev/null 2>&1; then
    echo "Error: patchelf is required to build relocatable Linux release bundles." >&2
    exit 1
fi

CMAKE_VERSION_OVERRIDE=""
if [[ "${VERSION}" != "dev" ]]; then
    CMAKE_VERSION_OVERRIDE="${VERSION}"
fi

echo "==> Building Release ptyshark + dumpcap (${VERSION}, ${OS}-${ARCH})..."
PTYSHARK_USE_LOCAL_SIBLINGS="${PTYSHARK_USE_LOCAL_SIBLINGS:-0}" \
CMAKE_BUILD_TYPE=Release \
BUILD_TSHARK=OFF \
BUILD_TESTS=OFF \
"${SCRIPT_DIR}/build.sh" "${WIRESHARK_SRC}" "${BUILD_DIR}" \
    -DENABLE_WERROR=OFF \
    -DPTYSHARK_EMBED_BUILD_QML_PATHS=OFF \
    "-DPTYSHARK_VERSION_OVERRIDE=${CMAKE_VERSION_OVERRIDE}"

RUN_DIR="${BUILD_DIR}/run"
if [[ ! -x "${RUN_DIR}/ptyshark" ]]; then
    echo "Expected executable not found: ${RUN_DIR}/ptyshark" >&2
    exit 1
fi

WS_BUILD_DIR="${BUILD_DIR}/wireshark"
if [[ ! -f "${WS_BUILD_DIR}/config.h" && -f "${BUILD_DIR}/CMakeCache.txt" ]]; then
    cached_ws_build="$(sed -n 's/^WIRESHARK_BUILD_DIR:[A-Z]*=//p' "${BUILD_DIR}/CMakeCache.txt" | head -n 1)"
    if [[ -n "${cached_ws_build}" && -f "${cached_ws_build}/config.h" ]]; then
        WS_BUILD_DIR="${cached_ws_build}"
    fi
fi
if [[ ! -f "${WS_BUILD_DIR}/config.h" ]]; then
    echo "Error: Wireshark config.h not found under ${WS_BUILD_DIR}" >&2
    exit 1
fi

WS_VERSION="$(sed -n 's/^#define VERSION "\([^"]*\)"/\1/p' "${WS_BUILD_DIR}/config.h" | head -n 1)"
if [[ -z "${WS_VERSION}" ]]; then
    echo "Error: Could not read Wireshark VERSION from ${WS_BUILD_DIR}/config.h" >&2
    exit 1
fi

WS_VCS_VERSION=""
WS_COMMIT_RAW=""
if [[ -f "${WS_BUILD_DIR}/vcs_version.h" ]]; then
    WS_VCS_VERSION="$(sed -n 's/^#define WIRESHARK_VCS_VERSION "\([^"]*\)"/\1/p' "${WS_BUILD_DIR}/vcs_version.h" | head -n 1)"
    WS_COMMIT_RAW="$(sed -n 's/^#define WIRESHARK_VCS_COMMIT_ID "\([^"]*\)"/\1/p' "${WS_BUILD_DIR}/vcs_version.h" | head -n 1)"
fi
WS_COMMIT_SHORT="${WS_COMMIT_RAW#g}"
WS_COMMIT_SHORT="${WS_COMMIT_SHORT:0:7}"

WS_IS_EXACT_RELEASE=0
if [[ -z "${WS_COMMIT_SHORT}" ]]; then
    WS_IS_EXACT_RELEASE=1
elif [[ "${WS_VCS_VERSION}" == "v${WS_VERSION}" || "${WS_VCS_VERSION}" == "${WS_VERSION}" ]]; then
    WS_IS_EXACT_RELEASE=1
else
    WS_TAG_PREFIX="v${WS_VERSION}-0-g"
    if [[ "${WS_VCS_VERSION}" == "${WS_TAG_PREFIX}"* ]]; then
        WS_TAIL="${WS_VCS_VERSION#"${WS_TAG_PREFIX}"}"
        if [[ -n "${WS_TAIL}" && "${WS_TAIL}" =~ ^[0-9a-fA-F]+$ ]]; then
            WS_IS_EXACT_RELEASE=1
        fi
    fi
fi

if [[ "${WS_IS_EXACT_RELEASE}" -eq 1 ]]; then
    WS_TAG="${WS_VERSION}"
    WS_DISPLAY="Wireshark ${WS_VERSION}"
else
    WS_TAG="${WS_VERSION}-${WS_COMMIT_SHORT}"
    WS_DISPLAY="Wireshark ${WS_VERSION} / ${WS_COMMIT_SHORT}"
fi
WS_TAG="$(printf '%s' "${WS_TAG}" | tr -cs '0-9A-Za-z._-' '-' | sed 's/^-//;s/-$//')"
if [[ -z "${WS_TAG}" ]]; then
    echo "Error: Failed to derive Wireshark version tag" >&2
    exit 1
fi

BUNDLE_NAME="ptyshark-${VERSION}-ws${WS_TAG}-${OS}-${ARCH}"
STAGE_DIR="${DIST_DIR}/${BUNDLE_NAME}"
TARBALL="${DIST_DIR}/${BUNDLE_NAME}.tar.gz"
META_FILE="${DIST_DIR}/build-meta-${OS}-${ARCH}.env"

echo "==> Staging bundle ${BUNDLE_NAME} (${WS_DISPLAY}) in ${STAGE_DIR}..."
rm -rf "${STAGE_DIR}"
mkdir -p "${STAGE_DIR}/bin" "${STAGE_DIR}/lib" "${STAGE_DIR}/qml" "${STAGE_DIR}/share/wireshark" "${STAGE_DIR}/LICENSES"

cp -L "${RUN_DIR}/ptyshark" "${STAGE_DIR}/bin/ptyshark"
if [[ -x "${RUN_DIR}/dumpcap" ]]; then
    cp -L "${RUN_DIR}/dumpcap" "${STAGE_DIR}/bin/dumpcap"
fi

cat > "${STAGE_DIR}/bin/qt.conf" <<'EOF'
[Paths]
Prefix = ..
Libraries = lib
QmlImports = qml
EOF

# Runtime Wireshark data files (coloring_rules.jsonc, wka, dfilters, radius/, etc.)
if [[ -d "${RUN_DIR}/share/wireshark" ]]; then
    cp -a "${RUN_DIR}/share/wireshark/." "${STAGE_DIR}/share/wireshark/"
elif [[ -d "${RUN_DIR}/Wireshark.app/Contents/Resources/share/wireshark" ]]; then
    cp -a "${RUN_DIR}/Wireshark.app/Contents/Resources/share/wireshark/." "${STAGE_DIR}/share/wireshark/"
else
    echo "Error: Wireshark runtime data directory not found under ${RUN_DIR}" >&2
    exit 1
fi

# Collect QML import directories exported by CMake (works for both FetchContent and find_package)
QML_IMPORT_DIRS=()
if [[ -f "${BUILD_DIR}/ptyshark_qml_import_paths.txt" ]]; then
    while IFS= read -r line; do
        [[ -n "${line}" && -d "${line}" ]] && QML_IMPORT_DIRS+=("${line}")
    done < "${BUILD_DIR}/ptyshark_qml_import_paths.txt"
fi
if [[ "${#QML_IMPORT_DIRS[@]}" -eq 0 && -d "${BUILD_DIR}/qml" ]]; then
    QML_IMPORT_DIRS+=("${BUILD_DIR}/qml")
fi

# Copy QmlTui and QmlTui.Dock QML modules (excluding build artifacts)
for qml_root in "${QML_IMPORT_DIRS[@]}"; do
    if [[ -d "${qml_root}/QmlTui" ]]; then
        mkdir -p "${STAGE_DIR}/qml/QmlTui"
        (
            cd "${qml_root}/QmlTui"
            find -L . -type f \( -name 'qmldir' -o -name '*.qml' -o -name '*.qmltypes' -o -name '*.so' -o -name '*.so.[0-9]*' -o -name '*.dylib' \) \
                -print0 | while IFS= read -r -d '' f; do
                mkdir -p "${STAGE_DIR}/qml/QmlTui/$(dirname "$f")"
                cp -L "$f" "${STAGE_DIR}/qml/QmlTui/$f"
            done
        )
    fi
done

for required_qml in "QmlTui/qmldir" "QmlTui/Controls/qmldir" "QmlTui/Dock/qmldir" "QmlTui/PtyView/qmldir"; do
    if [[ ! -f "${STAGE_DIR}/qml/${required_qml}" ]]; then
        echo "Error: required QML module file missing from staged bundle: ${required_qml}" >&2
        exit 1
    fi
done

# Locate Qt's QML install directory matching the Qt6 used by CMake first,
# then fall back to QT_ROOT_DIR / QT_QMAKE / PATH tools.
QT_QML_DIR=""
if [[ -f "${BUILD_DIR}/CMakeCache.txt" ]]; then
    cached_qt6_dir="$(sed -n 's/^Qt6_DIR:[A-Z]*=//p' "${BUILD_DIR}/CMakeCache.txt" | head -n 1)"
    if [[ -n "${cached_qt6_dir}" && -d "${cached_qt6_dir}" ]]; then
        for cand in \
            "$(cd "${cached_qt6_dir}/../../.." 2>/dev/null && pwd)/qml" \
            "$(cd "${cached_qt6_dir}/../.." 2>/dev/null && pwd)/qml" \
            "$(cd "${cached_qt6_dir}/../.." 2>/dev/null && pwd)/qt6/qml"; do
            if [[ -d "${cand}/QtQml" ]]; then
                QT_QML_DIR="${cand}"
                break
            fi
        done
    fi
fi
if [[ -z "${QT_QML_DIR}" && -n "${QT_ROOT_DIR:-}" && -d "${QT_ROOT_DIR}/qml/QtQml" ]]; then
    QT_QML_DIR="${QT_ROOT_DIR}/qml"
fi
if [[ -z "${QT_QML_DIR}" ]]; then
    for tool in "${QT_QMAKE:-}" "${QT_ROOT_DIR:-}/bin/qtpaths6" "${QT_ROOT_DIR:-}/bin/qmake6" qtpaths6 qtpaths qmake6 qmake; do
        [[ -z "${tool}" || "${tool}" == "/bin/qtpaths6" || "${tool}" == "/bin/qmake6" ]] && continue
        if command -v "${tool}" >/dev/null 2>&1 || [[ -x "${tool}" ]]; then
            case "$(basename "${tool}")" in
                qtpaths*) QT_QML_DIR="$("${tool}" --query QT_INSTALL_QML 2>/dev/null || true)" ;;
                qmake*)   QT_QML_DIR="$("${tool}" -query QT_INSTALL_QML 2>/dev/null || true)" ;;
            esac
            [[ -n "${QT_QML_DIR}" && -d "${QT_QML_DIR}/QtQml" ]] && break
        fi
    done
fi

if [[ -z "${QT_QML_DIR}" || ! -d "${QT_QML_DIR}/QtQml" ]]; then
    echo "Could not locate Qt6 QtQml directory (set QT_QMAKE or ensure qmake6/qtpaths6 is in PATH)." >&2
    exit 1
fi

mkdir -p "${STAGE_DIR}/qml/QtQml"
for f in qmldir libqmlplugin.so libqmlplugin.dylib plugins.qmltypes; do
    if [[ -f "${QT_QML_DIR}/QtQml/${f}" ]]; then
        cp -L "${QT_QML_DIR}/QtQml/${f}" "${STAGE_DIR}/qml/QtQml/${f}"
    fi
done
for submod in Models WorkerScript; do
    if [[ -d "${QT_QML_DIR}/QtQml/${submod}" ]]; then
        mkdir -p "${STAGE_DIR}/qml/QtQml/${submod}"
        (
            cd "${QT_QML_DIR}/QtQml/${submod}"
            find -L . -maxdepth 1 -type f \( -name 'qmldir' -o -name '*.qmltypes' -o -name '*.so' -o -name '*.so.[0-9]*' -o -name '*.dylib' \) \
                -print0 | while IFS= read -r -d '' f; do
                cp -L "$f" "${STAGE_DIR}/qml/QtQml/${submod}/${f#./}"
            done
        )
    fi
done
if [[ ! -f "${STAGE_DIR}/qml/QtQml/qmldir" ]]; then
    echo "Error: failed to stage QtQml/qmldir from ${QT_QML_DIR}" >&2
    exit 1
fi

# Documentation and licenses
cp "${TUI_DIR}/LICENSE" "${STAGE_DIR}/LICENSE"
cp "${TUI_DIR}/LICENSES/GPL-3.0.txt" "${STAGE_DIR}/LICENSES/GPL-3.0.txt"
cp "${TUI_DIR}/README.md" "${STAGE_DIR}/README.md"
cat > "${STAGE_DIR}/LICENSES/THIRD_PARTY.txt" <<'EOF'
This bundle dynamically links and redistributes libraries from:
- Wireshark (GPL-2.0-or-later): https://www.wireshark.org/
- Qt 6 Core / Qml / Network (LGPL-3.0 / GPL-3.0): https://www.qt.io/
- QmlTui (MIT / BSD / LGPL): https://github.com/qmltui/qmltui
- QmlTui.Dock (BSD-3-Clause): https://github.com/qmltui/dock
- QmlTui.PtyView (BSD-3-Clause) and libvterm (MIT): https://github.com/qmltui/ptyview

Combined distribution is provided under GPL-3.0-or-later (compatible with
Wireshark's GPL-2.0-or-later and Qt's LGPL-3.0/GPL-3.0). See LICENSE
(GPL-2.0) and LICENSES/GPL-3.0.txt (GPL-3.0).
EOF
if [[ -f "${TUI_DIR}/doc/ptyshark.adoc" ]]; then
    mkdir -p "${STAGE_DIR}/share/doc/ptyshark"
    cp "${TUI_DIR}/doc/ptyshark.adoc" "${STAGE_DIR}/share/doc/ptyshark/ptyshark.adoc"
fi

# Bundle shared libraries
if [[ "${OS}" == "linux" ]]; then
    echo "==> Collecting Linux shared library dependencies..."
    is_excluded_linux_lib() {
        case "$1" in
            linux-vdso.so*|ld-linux*.so*|libc.so*|libm.so*|libdl.so*|libpthread.so*|\
            librt.so*|libresolv.so*|libnss_*.so*|libutil.so*|libanl.so*|libcrypt.so*|\
            libgcc_s.so*|libstdc++.so*|libBrokenLocale.so*|libthread_db.so*)
                return 0 ;;
            *)
                return 1 ;;
        esac
    }

    declare -A COPIED_LIBS=()
    MISSING_LIBS=()
    collect_linux_deps() {
        local bin="$1"
        local ws_run_dir="${WS_BUILD_DIR}/run"
        local search_path="${RUN_DIR}:${STAGE_DIR}/lib"
        if [[ -d "${ws_run_dir}" ]]; then
            search_path="${search_path}:${ws_run_dir}"
        fi
        local ldd_out
        if ! ldd_out="$(LD_LIBRARY_PATH="${search_path}:${LD_LIBRARY_PATH:-}" ldd "${bin}")"; then
            echo "Error: ldd failed on ${bin}" >&2
            exit 1
        fi
        while IFS= read -r line; do
            if [[ "${line}" == *"not found"* ]]; then
                MISSING_LIBS+=("${bin}: ${line}")
                continue
            fi
            # Match: "libfoo.so.1 => /path/to/libfoo.so.1 (0x...)"
            if [[ "${line}" =~ ^[[:space:]]*([^[:space:]]+)[[:space:]]*=\>[[:space:]]*([^[:space:]]+) ]]; then
                local soname
                soname="$(basename "${BASH_REMATCH[1]}")"
                local resolved="${BASH_REMATCH[2]}"
                [[ ! -f "${resolved}" ]] && continue
                if is_excluded_linux_lib "${soname}"; then
                    continue
                fi
                if [[ -z "${COPIED_LIBS[${soname}]:-}" ]]; then
                    COPIED_LIBS["${soname}"]=1
                    cp -L "${resolved}" "${STAGE_DIR}/lib/${soname}"
                    chmod 0755 "${STAGE_DIR}/lib/${soname}"
                fi
            fi
        done <<< "${ldd_out}"
    }

    # Initial pass over executables and QML plugins
    collect_linux_deps "${STAGE_DIR}/bin/ptyshark"
    [[ -x "${STAGE_DIR}/bin/dumpcap" ]] && collect_linux_deps "${STAGE_DIR}/bin/dumpcap"
    while IFS= read -r -d '' plugin; do
        collect_linux_deps "${plugin}"
    done < <(find -L "${STAGE_DIR}/qml" -type f \( -name '*.so' -o -name '*.so.[0-9]*' \) -print0)

    # Fixpoint pass over newly copied libs so all transitive deps are included
    prev_count=0
    while true; do
        cur_count="${#COPIED_LIBS[@]}"
        [[ "${cur_count}" -eq "${prev_count}" ]] && break
        prev_count="${cur_count}"
        for libfile in "${STAGE_DIR}/lib/"*; do
            [[ -f "${libfile}" ]] && collect_linux_deps "${libfile}"
        done
    done

    if [[ "${#MISSING_LIBS[@]}" -gt 0 ]]; then
        echo "Error: unresolved Linux shared library dependencies:" >&2
        printf '  %s\n' "${MISSING_LIBS[@]}" >&2
        exit 1
    fi

    # Verify zero forbidden GUI/test libraries were pulled into the bundle
    if find "${STAGE_DIR}/lib" -maxdepth 1 -type f | grep -qiE 'Qt6Gui|Qt6Widgets|Qt6Test|QmlTuiRunner'; then
        echo "Error: forbidden Qt6Gui/Qt6Widgets/Qt6Test/QmlTuiRunner library staged in ${STAGE_DIR}/lib" >&2
        exit 1
    fi

    echo "==> Patching RPATH with patchelf..."
    patchelf --force-rpath --set-rpath "\$ORIGIN/../lib" "${STAGE_DIR}/bin/ptyshark"
    if [[ -x "${STAGE_DIR}/bin/dumpcap" ]]; then
        patchelf --force-rpath --set-rpath "\$ORIGIN/../lib" "${STAGE_DIR}/bin/dumpcap"
    fi
    for libfile in "${STAGE_DIR}/lib/"*; do
        if [[ -f "${libfile}" ]]; then
            patchelf --force-rpath --set-rpath "\$ORIGIN" "${libfile}"
        fi
    done
    while IFS= read -r -d '' plugin; do
        rel="$(python3 -c 'import os, sys; print(os.path.relpath(sys.argv[1], os.path.dirname(sys.argv[2])))' "${STAGE_DIR}/lib" "${plugin}")"
        patchelf --force-rpath --set-rpath "\$ORIGIN/${rel}" "${plugin}"
    done < <(find -L "${STAGE_DIR}/qml" -type f \( -name '*.so' -o -name '*.so.[0-9]*' \) -print0)

    if command -v strip >/dev/null 2>&1; then
        echo "==> Stripping binaries and shared libraries..."
        strip --strip-unneeded "${STAGE_DIR}/bin/ptyshark" 2>/dev/null || true
        if [[ -x "${STAGE_DIR}/bin/dumpcap" ]]; then
            strip --strip-unneeded "${STAGE_DIR}/bin/dumpcap" 2>/dev/null || true
        fi
        find "${STAGE_DIR}/lib" "${STAGE_DIR}/qml" -type f \( -name '*.so' -o -name '*.so.[0-9]*' \) -exec strip --strip-unneeded {} + 2>/dev/null || true
    fi
elif [[ "${OS}" == "darwin" ]]; then
    echo "==> Collecting macOS dylib/framework dependencies..."
    MACOS_QML_ARGS=()
    for qml_root in "${QML_IMPORT_DIRS[@]}"; do
        MACOS_QML_ARGS+=("--qml-dir" "${qml_root}")
    done
    python3 "${SCRIPT_DIR}/bundle_macos.py" \
        --stage "${STAGE_DIR}" \
        --run-dir "${RUN_DIR}" \
        --qt-qml-dir "${QT_QML_DIR}" \
        "${MACOS_QML_ARGS[@]}"
fi

echo "==> Creating archive ${TARBALL}..."
mkdir -p "${DIST_DIR}"
if tar --version 2>/dev/null | grep -qi 'GNU tar'; then
    tar --owner=0 --group=0 --numeric-owner -C "${DIST_DIR}" -czf "${TARBALL}" "${BUNDLE_NAME}"
else
    tar --uid 0 --gid 0 -C "${DIST_DIR}" -czf "${TARBALL}" "${BUNDLE_NAME}"
fi

(
    cd "${DIST_DIR}"
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum "${BUNDLE_NAME}.tar.gz" > "${BUNDLE_NAME}.sha256"
    else
        shasum -a 256 "${BUNDLE_NAME}.tar.gz" > "${BUNDLE_NAME}.sha256"
    fi
)

QMLTUI_VERSION_BUILT=""
if [[ -f "${BUILD_DIR}/generated/ptyshark_version.h" ]]; then
    QMLTUI_VERSION_BUILT="$(sed -n 's/^#define PTYSHARK_QMLTUI_VERSION "\([^"]*\)"/\1/p' "${BUILD_DIR}/generated/ptyshark_version.h" | head -n 1)"
fi

{
    printf 'PTYSHARK_VERSION=%q\n' "${VERSION}"
    printf 'WIRESHARK_VERSION=%q\n' "${WS_VERSION}"
    printf 'WIRESHARK_VCS_VERSION=%q\n' "${WS_VCS_VERSION}"
    printf 'WIRESHARK_COMMIT=%q\n' "${WS_COMMIT_SHORT}"
    printf 'WIRESHARK_TAG=%q\n' "${WS_TAG}"
    printf 'WIRESHARK_DISPLAY=%q\n' "${WS_DISPLAY}"
    printf 'QMLTUI_VERSION=%q\n' "${QMLTUI_VERSION_BUILT}"
    printf 'BUNDLE_NAME=%q\n' "${BUNDLE_NAME}"
    printf 'TARBALL_NAME=%q\n' "${BUNDLE_NAME}.tar.gz"
} > "${META_FILE}"

echo "==> Done:"
ls -lh "${TARBALL}"
cat "${DIST_DIR}/${BUNDLE_NAME}.sha256"

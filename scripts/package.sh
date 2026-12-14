#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build and package a relocatable, self-contained wstui release bundle (.tar.gz)
# plus SHA256SUMS.txt on Linux and macOS.
#
# Usage:
#   ./scripts/package.sh [wireshark_src] [build_dir] [dist_dir] [version]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TUI_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
WIRESHARK_SRC="${1:-${WIRESHARK_SRC:-${TUI_DIR}/../wireshark}}"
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

BUNDLE_NAME="wstui-${VERSION}-${OS}-${ARCH}"
STAGE_DIR="${DIST_DIR}/${BUNDLE_NAME}"
TARBALL="${DIST_DIR}/${BUNDLE_NAME}.tar.gz"

echo "==> Building Release wstui + dumpcap (${BUNDLE_NAME})..."
EXTRA_ARGS=()
if [[ -n "${QMLTUI_GIT_REPOSITORY:-}" ]]; then
    EXTRA_ARGS+=("-DQMLTUI_GIT_REPOSITORY=${QMLTUI_GIT_REPOSITORY}")
fi
if [[ -n "${QMLTUI_GIT_TAG:-}" ]]; then
    EXTRA_ARGS+=("-DQMLTUI_GIT_TAG=${QMLTUI_GIT_TAG}")
fi
if [[ -n "${QMLTUI_DOCK_GIT_REPOSITORY:-}" ]]; then
    EXTRA_ARGS+=("-DQMLTUI_DOCK_GIT_REPOSITORY=${QMLTUI_DOCK_GIT_REPOSITORY}")
fi
if [[ -n "${QMLTUI_DOCK_GIT_TAG:-}" ]]; then
    EXTRA_ARGS+=("-DQMLTUI_DOCK_GIT_TAG=${QMLTUI_DOCK_GIT_TAG}")
fi

CMAKE_BUILD_TYPE=Release \
BUILD_TSHARK=OFF \
"${SCRIPT_DIR}/build.sh" "${WIRESHARK_SRC}" "${BUILD_DIR}" \
    -DENABLE_WERROR=OFF \
    -DENABLE_WIRESHARK_TUI_TESTS=OFF \
    "${EXTRA_ARGS[@]}"

RUN_DIR="${BUILD_DIR}/run"
if [[ ! -x "${RUN_DIR}/wstui" ]]; then
    echo "Expected executable not found: ${RUN_DIR}/wstui" >&2
    exit 1
fi

echo "==> Staging bundle in ${STAGE_DIR}..."
rm -rf "${STAGE_DIR}"
mkdir -p "${STAGE_DIR}/bin" "${STAGE_DIR}/lib" "${STAGE_DIR}/qml" "${STAGE_DIR}/share/wireshark" "${STAGE_DIR}/LICENSES"

cp -L "${RUN_DIR}/wstui" "${STAGE_DIR}/bin/wstui"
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
fi

# Copy QmlTui QML modules (excluding build artifacts)
if [[ -d "${BUILD_DIR}/qml/QmlTui" ]]; then
    mkdir -p "${STAGE_DIR}/qml/QmlTui"
    (
        cd "${BUILD_DIR}/qml/QmlTui"
        find . -type f \( -name 'qmldir' -o -name '*.qml' -o -name '*.qmltypes' -o -name '*.so*' -o -name '*.dylib' \) \
            -print0 | while IFS= read -r -d '' f; do
            mkdir -p "${STAGE_DIR}/qml/QmlTui/$(dirname "$f")"
            cp -L "$f" "${STAGE_DIR}/qml/QmlTui/$f"
        done
    )
fi

# Locate Qt's QML install directory and copy QtQml module (qmldir + plugin)
QT_QML_DIR=""
for tool in "${QT_QMAKE:-}" qtpaths6 qtpaths qmake6 qmake; do
    [[ -z "${tool}" ]] && continue
    if command -v "${tool}" >/dev/null 2>&1; then
        case "$(basename "${tool}")" in
            qtpaths*) QT_QML_DIR="$("${tool}" --query QT_INSTALL_QML 2>/dev/null || true)" ;;
            qmake*)   QT_QML_DIR="$("${tool}" -query QT_INSTALL_QML 2>/dev/null || true)" ;;
        esac
        [[ -n "${QT_QML_DIR}" && -d "${QT_QML_DIR}/QtQml" ]] && break
    fi
done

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

# Documentation and licenses
cp "${TUI_DIR}/LICENSE" "${STAGE_DIR}/LICENSE"
cp "${TUI_DIR}/README.md" "${STAGE_DIR}/README.md"
cat > "${STAGE_DIR}/LICENSES/THIRD_PARTY.txt" <<'EOF'
This bundle dynamically links and redistributes libraries from:
- Wireshark (GPL-2.0-or-later): https://www.wireshark.org/
- Qt 6 Core / Qml / Network (LGPL-3.0 / GPL-3.0): https://www.qt.io/
- QmlTui (MIT / BSD / LGPL): https://github.com/qmltui/qmltui
- QmlTui.Dock (BSD-3-Clause): https://github.com/qmltui/dock

Combined distribution is provided under GPL-3.0-or-later (compatible with
Wireshark's GPL-2.0-or-later and Qt's LGPL-3.0/GPL-3.0).
EOF
if [[ -f "${TUI_DIR}/doc/wstui.adoc" ]]; then
    mkdir -p "${STAGE_DIR}/share/doc/wstui"
    cp "${TUI_DIR}/doc/wstui.adoc" "${STAGE_DIR}/share/doc/wstui/wstui.adoc"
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
    collect_linux_deps() {
        local bin="$1"
        while IFS= read -r line; do
            # Match: "libfoo.so.1 => /path/to/libfoo.so.1 (0x...)"
            if [[ "${line}" =~ ^[[:space:]]*([^[:space:]]+)[[:space:]]*=\>[[:space:]]*([^[:space:]]+) ]]; then
                local soname
                soname="$(basename "${BASH_REMATCH[1]}")"
                local resolved="${BASH_REMATCH[2]}"
                [[ "${resolved}" == "not" || ! -f "${resolved}" ]] && continue
                if is_excluded_linux_lib "${soname}"; then
                    continue
                fi
                if [[ -z "${COPIED_LIBS[${soname}]:-}" ]]; then
                    COPIED_LIBS["${soname}"]=1
                    cp -L "${resolved}" "${STAGE_DIR}/lib/${soname}"
                    chmod 0755 "${STAGE_DIR}/lib/${soname}"
                fi
            fi
        done < <(LD_LIBRARY_PATH="${RUN_DIR}:${STAGE_DIR}/lib:${LD_LIBRARY_PATH:-}" ldd "${bin}" 2>/dev/null || true)
    }

    # Initial pass over executables and QML plugins
    collect_linux_deps "${STAGE_DIR}/bin/wstui"
    [[ -x "${STAGE_DIR}/bin/dumpcap" ]] && collect_linux_deps "${STAGE_DIR}/bin/dumpcap"
    while IFS= read -r -d '' plugin; do
        collect_linux_deps "${plugin}"
    done < <(find "${STAGE_DIR}/qml" -type f -name '*.so*' -print0)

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

    # Patch RPATH/RUNPATH if patchelf is available
    if command -v patchelf >/dev/null 2>&1; then
        echo "==> Patching RUNPATH with patchelf..."
        patchelf --force-rpath --set-rpath '$ORIGIN/../lib' "${STAGE_DIR}/bin/wstui"
        [[ -x "${STAGE_DIR}/bin/dumpcap" ]] && patchelf --force-rpath --set-rpath '$ORIGIN/../lib' "${STAGE_DIR}/bin/dumpcap"
        for libfile in "${STAGE_DIR}/lib/"*; do
            [[ -f "${libfile}" ]] && patchelf --force-rpath --set-rpath '$ORIGIN' "${libfile}" || true
        done
        while IFS= read -r -d '' plugin; do
            rel="$(python3 -c 'import os, sys; print(os.path.relpath(sys.argv[1], os.path.dirname(sys.argv[2])))' "${STAGE_DIR}/lib" "${plugin}")"
            patchelf --force-rpath --set-rpath "\$ORIGIN/${rel}" "${plugin}" || true
        done < <(find "${STAGE_DIR}/qml" -type f -name '*.so*' -print0)
    fi

    if command -v strip >/dev/null 2>&1; then
        echo "==> Stripping binaries and shared libraries..."
        strip --strip-unneeded "${STAGE_DIR}/bin/wstui" 2>/dev/null || true
        [[ -x "${STAGE_DIR}/bin/dumpcap" ]] && strip --strip-unneeded "${STAGE_DIR}/bin/dumpcap" 2>/dev/null || true
        find "${STAGE_DIR}/lib" "${STAGE_DIR}/qml" -type f -name '*.so*' -exec strip --strip-unneeded {} + 2>/dev/null || true
    fi
elif [[ "${OS}" == "darwin" ]]; then
    echo "==> Collecting macOS dylib/framework dependencies..."
    python3 - "${STAGE_DIR}" "${RUN_DIR}" <<'PYEOF'
import os, shutil, subprocess, sys

stage = os.path.abspath(sys.argv[1])
run_dir = os.path.abspath(sys.argv[2])
lib_dir = os.path.join(stage, "lib")

def otool_deps(path):
    out = subprocess.check_output(["otool", "-L", path], text=True)
    deps = []
    for line in out.splitlines()[1:]:
        dep = line.strip().split(" ", 1)[0]
        if dep:
            deps.append(dep)
    return deps

def is_system(dep):
    return dep.startswith("/usr/lib/") or dep.startswith("/System/Library/")

def resolve_dep(dep, loader_path):
    if dep.startswith("@rpath/"):
        rel = dep[len("@rpath/"):]
        candidates = [
            os.path.join(run_dir, rel),
            os.path.join(run_dir, os.path.basename(rel)),
        ]
        # Also query Qt lib dir if available
        for tool in ("qtpaths6", "qmake6", "qmake"):
            if shutil.which(tool):
                try:
                    qt_libs = subprocess.check_output(
                        [tool, "--query" if "qtpaths" in tool else "-query", "QT_INSTALL_LIBS"],
                        text=True
                    ).strip()
                    candidates.append(os.path.join(qt_libs, rel))
                except Exception:
                    pass
                break
        for c in candidates:
            if os.path.exists(c):
                return os.path.realpath(c)
        return None
    if dep.startswith("@loader_path/"):
        c = os.path.join(os.path.dirname(loader_path), dep[len("@loader_path/"):])
        return os.path.realpath(c) if os.path.exists(c) else None
    if dep.startswith("@executable_path/"):
        c = os.path.join(run_dir, dep[len("@executable_path/"):])
        return os.path.realpath(c) if os.path.exists(c) else None
    return os.path.realpath(dep) if os.path.exists(dep) else None

queue = [os.path.join(stage, "bin", "wstui")]
if os.path.exists(os.path.join(stage, "bin", "dumpcap")):
    queue.append(os.path.join(stage, "bin", "dumpcap"))
for root, _, files in os.walk(os.path.join(stage, "qml")):
    for f in files:
        if f.endswith(".dylib") or f.endswith(".so"):
            queue.append(os.path.join(root, f))

seen_files = set()
copied = {}

while queue:
    target = queue.pop(0)
    if target in seen_files:
        continue
    seen_files.add(target)
    os.chmod(target, 0o755)
    rel_to_lib = os.path.relpath(lib_dir, os.path.dirname(target))
    loader_prefix = "@loader_path" if rel_to_lib == "." else f"@loader_path/{rel_to_lib}"

    for dep in otool_deps(target):
        if is_system(dep):
            continue
        if os.path.basename(dep) == os.path.basename(target) and not dep.startswith("@"):
            continue
        resolved = resolve_dep(dep, target)
        if not resolved:
            continue
        base = os.path.basename(resolved)
        dest = os.path.join(lib_dir, base)
        if base not in copied:
            shutil.copy2(resolved, dest)
            os.chmod(dest, 0o755)
            subprocess.run(["install_name_tool", "-id", f"@loader_path/{base}", dest], check=False)
            copied[base] = dest
            queue.append(dest)
        subprocess.run(["install_name_tool", "-change", dep, f"{loader_prefix}/{base}", target], check=False)

# Re-sign ad-hoc after install_name_tool edits (required on Apple Silicon)
for path in seen_files:
    subprocess.run(["codesign", "--force", "--sign", "-", path], check=False)
PYEOF
fi

echo "==> Creating archive ${TARBALL}..."
mkdir -p "${DIST_DIR}"
tar -C "${DIST_DIR}" -czf "${TARBALL}" "${BUNDLE_NAME}"

(
    cd "${DIST_DIR}"
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum "${BUNDLE_NAME}.tar.gz" > "${BUNDLE_NAME}.sha256"
    else
        shasum -a 256 "${BUNDLE_NAME}.tar.gz" > "${BUNDLE_NAME}.sha256"
    fi
)

echo "==> Done:"
ls -lh "${TARBALL}"
cat "${DIST_DIR}/${BUNDLE_NAME}.sha256"

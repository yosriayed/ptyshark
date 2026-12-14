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
    ${EXTRA_ARGS[@]+"${EXTRA_ARGS[@]}"}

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
elif [[ -d "${RUN_DIR}/Wireshark.app/Contents/Resources/share/wireshark" ]]; then
    cp -a "${RUN_DIR}/Wireshark.app/Contents/Resources/share/wireshark/." "${STAGE_DIR}/share/wireshark/"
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
if [[ -n "${QT_ROOT_DIR:-}" && -d "${QT_ROOT_DIR}/qml/QtQml" ]]; then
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
    python3 - "${STAGE_DIR}" "${RUN_DIR}" "${BUILD_DIR}" "${QT_QML_DIR}" <<'PYEOF'
import os, platform, shutil, subprocess, sys

stage = os.path.abspath(sys.argv[1])
run_dir = os.path.abspath(sys.argv[2])
build_dir = os.path.abspath(sys.argv[3])
qt_qml_dir = os.path.abspath(sys.argv[4])
lib_dir = os.path.join(stage, "lib")
host_arch = platform.machine()

def thin_if_fat(path):
    info = subprocess.check_output(["lipo", "-info", path], text=True)
    if "Architectures in the fat file:" in info and host_arch in info.split():
        tmp = path + ".thin"
        subprocess.run(["lipo", path, "-thin", host_arch, "-output", tmp], check=True)
        os.replace(tmp, path)
        os.chmod(path, 0o755)

def otool_deps(path):
    out = subprocess.check_output(["otool", "-L", path], text=True)
    deps = []
    for line in out.splitlines():
        if not line.startswith(("\t", " ")):
            continue
        dep = line.strip().split(" ", 1)[0]
        if dep and dep not in deps:
            deps.append(dep)
    return deps

def otool_ids(path):
    out = subprocess.check_output(["otool", "-D", path], text=True)
    ids = set()
    for line in out.splitlines():
        s = line.strip()
        if s and not s.endswith(":"):
            ids.add(s)
    return ids

def otool_rpaths(path, orig_dir):
    if not path or not os.path.exists(path):
        return []
    out = subprocess.check_output(["otool", "-l", path], text=True)
    rpaths = []
    in_rpath = False
    for line in out.splitlines():
        s = line.strip()
        if s.startswith("cmd "):
            in_rpath = (s == "cmd LC_RPATH")
        elif in_rpath and s.startswith("path "):
            val = s[len("path "):].rsplit(" (offset ", 1)[0].strip()
            if val == "@loader_path":
                val = orig_dir
            elif val.startswith("@loader_path/"):
                val = os.path.normpath(os.path.join(orig_dir, val[len("@loader_path/"):]))
            elif val == "@executable_path":
                val = run_dir
            elif val.startswith("@executable_path/"):
                val = os.path.normpath(os.path.join(run_dir, val[len("@executable_path/"):]))
            if os.path.isdir(val) and val not in rpaths:
                rpaths.append(val)
            in_rpath = False
    return rpaths

def is_system(dep):
    return dep.startswith("/usr/lib/") or dep.startswith("/System/Library/")

qt_lib_dirs = []
if os.environ.get("QT_ROOT_DIR"):
    cand = os.path.join(os.environ["QT_ROOT_DIR"], "lib")
    if os.path.isdir(cand):
        qt_lib_dirs.append(cand)
for tool in ("qtpaths6", "qmake6", "qmake"):
    if shutil.which(tool):
        try:
            ql = subprocess.check_output(
                [tool, "--query" if "qtpaths" in tool else "-query", "QT_INSTALL_LIBS"],
                text=True
            ).strip()
            if os.path.isdir(ql) and ql not in qt_lib_dirs:
                qt_lib_dirs.append(ql)
        except Exception:
            pass

root_rpaths = []
for root_bin in (os.path.join(run_dir, "wstui"), os.path.join(run_dir, "dumpcap")):
    for rp in otool_rpaths(root_bin, run_dir):
        if rp not in root_rpaths:
            root_rpaths.append(rp)

fallback_dirs = [run_dir] + qt_lib_dirs + ["/opt/homebrew/lib", "/usr/local/lib"]

def resolve_dep(dep, orig_file, extra_rpaths):
    orig_dir = os.path.dirname(orig_file) if orig_file else run_dir
    if dep.startswith("@rpath/"):
        rel = dep[len("@rpath/"):]
        search_dirs = []
        for d in extra_rpaths + root_rpaths + [orig_dir] + fallback_dirs:
            if d and d not in search_dirs:
                search_dirs.append(d)
        for d in search_dirs:
            for c in (os.path.join(d, rel), os.path.join(d, os.path.basename(rel))):
                if os.path.isfile(c):
                    return os.path.realpath(c)
        return None
    if dep.startswith("@loader_path/"):
        rel = dep[len("@loader_path/"):]
        for base_dir in (orig_dir, run_dir):
            c = os.path.normpath(os.path.join(base_dir, rel))
            if os.path.isfile(c):
                return os.path.realpath(c)
        c = os.path.join(run_dir, os.path.basename(rel))
        return os.path.realpath(c) if os.path.isfile(c) else None
    if dep.startswith("@executable_path/"):
        rel = dep[len("@executable_path/"):]
        for c in (os.path.normpath(os.path.join(run_dir, rel)), os.path.join(run_dir, os.path.basename(rel))):
            if os.path.isfile(c):
                return os.path.realpath(c)
        return None
    return os.path.realpath(dep) if os.path.isfile(dep) else None

queue = []
orig_path = {}

def enqueue(staged_file, source_file):
    queue.append(staged_file)
    orig_path[staged_file] = os.path.realpath(source_file) if os.path.exists(source_file) else source_file

enqueue(os.path.join(stage, "bin", "wstui"), os.path.join(run_dir, "wstui"))
if os.path.exists(os.path.join(stage, "bin", "dumpcap")):
    enqueue(os.path.join(stage, "bin", "dumpcap"), os.path.join(run_dir, "dumpcap"))

qml_stage = os.path.join(stage, "qml")
for root, _, files in os.walk(qml_stage):
    for f in files:
        if f.endswith(".dylib") or f.endswith(".so"):
            staged = os.path.join(root, f)
            rel = os.path.relpath(staged, qml_stage)
            if rel.startswith("QtQml" + os.sep):
                src = os.path.join(qt_qml_dir, rel)
            else:
                src = os.path.join(build_dir, "qml", rel)
            enqueue(staged, src)

seen_files = set()
copied = {}
unresolved = []

while queue:
    target = queue.pop(0)
    if target in seen_files:
        continue
    seen_files.add(target)
    os.chmod(target, 0o755)
    thin_if_fat(target)
    rel_to_lib = os.path.relpath(lib_dir, os.path.dirname(target))
    loader_prefix = "@loader_path" if rel_to_lib == "." else f"@loader_path/{rel_to_lib}"
    own_ids = otool_ids(target)
    target_orig = orig_path.get(target, target)
    target_rpaths = otool_rpaths(target_orig, os.path.dirname(target_orig))

    for dep in otool_deps(target):
        if is_system(dep):
            continue
        if dep in own_ids:
            continue
        if dep.startswith("@loader_path/"):
            staged_cand = os.path.normpath(os.path.join(os.path.dirname(target), dep[len("@loader_path/"):]))
            if os.path.isfile(staged_cand) and staged_cand.startswith(stage + os.sep):
                continue
        resolved = resolve_dep(dep, target_orig, target_rpaths)
        if not resolved:
            unresolved.append((target, dep))
            continue
        base = os.path.basename(resolved)
        dest = os.path.join(lib_dir, base)
        if base not in copied:
            shutil.copy2(resolved, dest)
            os.chmod(dest, 0o755)
            thin_if_fat(dest)
            subprocess.run(["install_name_tool", "-id", f"@loader_path/{base}", dest], check=True)
            copied[base] = dest
            orig_path[dest] = resolved
            queue.append(dest)
        new_ref = f"{loader_prefix}/{base}"
        if dep != new_ref:
            subprocess.run(["install_name_tool", "-change", dep, new_ref, target], check=True)

if unresolved:
    print("error: unresolved non-system macOS dependencies:", file=sys.stderr)
    for t, d in unresolved:
        print(f"  {os.path.relpath(t, stage)} -> {d}", file=sys.stderr)
    sys.exit(1)

# Verify no non-system external dependencies remain
bad_refs = []
for path in sorted(seen_files):
    own_ids = otool_ids(path)
    for dep in otool_deps(path):
        if is_system(dep) or dep in own_ids:
            continue
        if dep.startswith("@loader_path/"):
            resolved_staged = os.path.normpath(os.path.join(os.path.dirname(path), dep[len("@loader_path/"):]))
            if os.path.isfile(resolved_staged) and resolved_staged.startswith(stage + os.sep):
                continue
        bad_refs.append((path, dep))

if bad_refs:
    print("error: non-relocatable macOS library references remain:", file=sys.stderr)
    for t, d in bad_refs:
        print(f"  {os.path.relpath(t, stage)} -> {d}", file=sys.stderr)
    sys.exit(1)

# Re-sign ad-hoc after install_name_tool edits (required on Apple Silicon)
for path in sorted(seen_files):
    subprocess.run(["codesign", "--force", "--sign", "-", path], check=True)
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

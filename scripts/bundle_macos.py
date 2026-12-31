#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Collect, rewrite, verify, and ad-hoc sign non-system macOS dylibs for ptyshark bundles."""
import argparse
import os
import platform
import shutil
import subprocess
import sys


def thin_if_fat(path: str, host_arch: str, thinned: set[str]) -> None:
    if path in thinned:
        return
    info = subprocess.check_output(["lipo", "-info", path], text=True)
    if "Architectures in the fat file:" in info and host_arch in info.split():
        tmp = path + ".thin"
        try:
            subprocess.run(["lipo", path, "-thin", host_arch, "-output", tmp], check=True)
            os.replace(tmp, path)
            os.chmod(path, 0o755)
        except Exception:
            if os.path.exists(tmp):
                os.unlink(tmp)
            raise
    thinned.add(path)


def otool_raw_rpaths(path: str) -> list[str]:
    if not path or not os.path.exists(path):
        return []
    out = subprocess.check_output(["otool", "-l", path], text=True)
    rpaths: list[str] = []
    in_rpath = False
    for line in out.splitlines():
        s = line.strip()
        if s.startswith("cmd "):
            in_rpath = s == "cmd LC_RPATH"
        elif in_rpath and s.startswith("path "):
            val = s[len("path "):].rsplit(" (offset ", 1)[0].strip()
            if val and val not in rpaths:
                rpaths.append(val)
            in_rpath = False
    return rpaths


def otool_deps(path: str) -> list[str]:
    out = subprocess.check_output(["otool", "-L", path], text=True)
    deps: list[str] = []
    for line in out.splitlines():
        if not line.startswith(("\t", " ")):
            continue
        dep = line.strip().split(" ", 1)[0]
        if dep and dep not in deps:
            deps.append(dep)
    return deps


def otool_ids(path: str) -> set[str]:
    out = subprocess.check_output(["otool", "-D", path], text=True)
    ids: set[str] = set()
    for line in out.splitlines():
        s = line.strip()
        if s and not s.endswith(":"):
            ids.add(s)
    return ids


def otool_rpaths(path: str, orig_dir: str, run_dir: str) -> list[str]:
    rpaths: list[str] = []
    for val in otool_raw_rpaths(path):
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
    return rpaths


def is_system(dep: str) -> bool:
    return dep.startswith("/usr/lib/") or dep.startswith("/System/Library/")


def discover_qt_lib_dirs(extra_qt_lib_dirs: list[str] | None = None) -> list[str]:
    dirs: list[str] = []
    for d in extra_qt_lib_dirs or []:
        if d and os.path.isdir(d) and d not in dirs:
            dirs.append(d)
    if os.environ.get("QT_ROOT_DIR"):
        cand = os.path.join(os.environ["QT_ROOT_DIR"], "lib")
        if os.path.isdir(cand) and cand not in dirs:
            dirs.append(cand)
    tools: list[str] = []
    if os.environ.get("QT_QMAKE"):
        tools.append(os.environ["QT_QMAKE"])
    tools.extend(["qtpaths6", "qmake6", "qmake"])
    for tool in tools:
        resolved_tool = tool if os.path.isfile(tool) else shutil.which(tool)
        if resolved_tool:
            try:
                ql = subprocess.check_output(
                    [resolved_tool, "--query" if "qtpaths" in os.path.basename(resolved_tool) else "-query",
                     "QT_INSTALL_LIBS"],
                    text=True,
                ).strip()
                if os.path.isdir(ql) and ql not in dirs:
                    dirs.append(ql)
            except Exception:
                pass
    return dirs


def find_source_qml_plugin(rel: str, qt_qml_dir: str, qml_dirs: list[str]) -> str:
    if rel.startswith("QtQml" + os.sep):
        cand = os.path.join(qt_qml_dir, rel)
        if os.path.exists(cand):
            return cand
    for qd in qml_dirs:
        cand = os.path.join(qd, rel)
        if os.path.exists(cand):
            return cand
    return os.path.join(qt_qml_dir, rel)


def bundle_macos(stage: str, run_dir: str, qml_dirs: list[str], qt_qml_dir: str,
                 qt_lib_dirs_arg: list[str] | None = None) -> int:
    stage = os.path.abspath(stage)
    run_dir = os.path.abspath(run_dir)
    qt_qml_dir = os.path.abspath(qt_qml_dir)
    qml_dirs = [os.path.abspath(d) for d in qml_dirs if d and os.path.isdir(d)]
    lib_dir = os.path.join(stage, "lib")
    host_arch = platform.machine()

    qt_lib_dirs = discover_qt_lib_dirs(qt_lib_dirs_arg)
    root_rpaths: list[str] = []
    for root_bin in (os.path.join(run_dir, "ptyshark"), os.path.join(run_dir, "dumpcap")):
        for rp in otool_rpaths(root_bin, run_dir, run_dir):
            if rp not in root_rpaths:
                root_rpaths.append(rp)

    fallback_dirs = [run_dir] + qt_lib_dirs + ["/opt/homebrew/lib", "/usr/local/lib"]

    def resolve_dep(dep: str, orig_file: str, extra_rpaths: list[str]) -> str | None:
        orig_dir = os.path.dirname(orig_file) if orig_file else run_dir
        if dep.startswith("@rpath/"):
            rel = dep[len("@rpath/"):]
            search_dirs: list[str] = []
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

    queue: list[str] = []
    orig_path: dict[str, str] = {}

    def enqueue(staged_file: str, source_file: str) -> None:
        queue.append(staged_file)
        orig_path[staged_file] = os.path.realpath(source_file) if os.path.exists(source_file) else source_file

    enqueue(os.path.join(stage, "bin", "ptyshark"), os.path.join(run_dir, "ptyshark"))
    if os.path.exists(os.path.join(stage, "bin", "dumpcap")):
        enqueue(os.path.join(stage, "bin", "dumpcap"), os.path.join(run_dir, "dumpcap"))

    qml_stage = os.path.join(stage, "qml")
    for root, _, files in os.walk(qml_stage):
        for f in files:
            if f.endswith(".dylib") or f.endswith(".so"):
                staged = os.path.join(root, f)
                rel = os.path.relpath(staged, qml_stage)
                src = find_source_qml_plugin(rel, qt_qml_dir, qml_dirs)
                enqueue(staged, src)

    seen_files: set[str] = set()
    thinned_files: set[str] = set()
    copied: dict[str, str] = {}
    copied_src: dict[str, str] = {}
    unresolved: list[tuple[str, str]] = []
    collisions: list[tuple[str, str, str]] = []

    while queue:
        target = queue.pop(0)
        if target in seen_files:
            continue
        seen_files.add(target)
        os.chmod(target, 0o755)
        thin_if_fat(target, host_arch, thinned_files)
        rel_to_lib = os.path.relpath(lib_dir, os.path.dirname(target))
        loader_prefix = "@loader_path" if rel_to_lib == "." else f"@loader_path/{rel_to_lib}"
        own_ids = otool_ids(target)
        target_orig = orig_path.get(target, target)
        target_rpaths = otool_rpaths(target_orig, os.path.dirname(target_orig), run_dir)

        for dep in otool_deps(target):
            if is_system(dep) or dep in own_ids:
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
                thin_if_fat(dest, host_arch, thinned_files)
                subprocess.run(["install_name_tool", "-id", f"@loader_path/{base}", dest], check=True)
                copied[base] = dest
                copied_src[base] = resolved
                orig_path[dest] = resolved
                queue.append(dest)
            elif copied_src[base] != resolved:
                collisions.append((base, copied_src[base], resolved))
            new_ref = f"{loader_prefix}/{base}"
            if dep != new_ref:
                subprocess.run(["install_name_tool", "-change", dep, new_ref, target], check=True)

        # Strip non-relocatable build-host LC_RPATH entries so staged binaries cannot load host libs.
        for raw_rpath in otool_raw_rpaths(target):
            if not raw_rpath.startswith(("@loader_path", "@executable_path")):
                subprocess.run(["install_name_tool", "-delete_rpath", raw_rpath, target], check=True)

    if collisions:
        print("error: macOS dylib basename collision detected:", file=sys.stderr)
        for base, src_a, src_b in collisions:
            print(f"  {base}: {src_a} vs {src_b}", file=sys.stderr)
        return 1

    if unresolved:
        print("error: unresolved non-system macOS dependencies:", file=sys.stderr)
        for t, d in unresolved:
            print(f"  {os.path.relpath(t, stage)} -> {d}", file=sys.stderr)
        return 1

    forbidden = ("QtGui", "QtWidgets", "QtTest", "QmlTuiRunner")
    bad_refs: list[tuple[str, str]] = []
    bad_rpaths: list[tuple[str, str]] = []
    forbidden_hits: list[tuple[str, str]] = []
    for path in sorted(seen_files):
        own_ids = otool_ids(path)
        for raw_rpath in otool_raw_rpaths(path):
            if not raw_rpath.startswith(("@loader_path", "@executable_path")):
                bad_rpaths.append((path, raw_rpath))
        for dep in otool_deps(path):
            if any(tok in dep for tok in forbidden):
                forbidden_hits.append((path, dep))
            if is_system(dep) or dep in own_ids:
                continue
            if dep.startswith("@loader_path/"):
                resolved_staged = os.path.normpath(os.path.join(os.path.dirname(path), dep[len("@loader_path/"):]))
                if os.path.isfile(resolved_staged) and resolved_staged.startswith(stage + os.sep):
                    continue
            bad_refs.append((path, dep))

    if forbidden_hits:
        print("error: forbidden GUI/test libraries found in macOS bundle:", file=sys.stderr)
        for t, d in forbidden_hits:
            print(f"  {os.path.relpath(t, stage)} -> {d}", file=sys.stderr)
        return 1

    if bad_refs:
        print("error: non-relocatable macOS library references remain:", file=sys.stderr)
        for t, d in bad_refs:
            print(f"  {os.path.relpath(t, stage)} -> {d}", file=sys.stderr)
        return 1

    if bad_rpaths:
        print("error: absolute build-host LC_RPATH entries remain:", file=sys.stderr)
        for t, rp in bad_rpaths:
            print(f"  {os.path.relpath(t, stage)} -> {rp}", file=sys.stderr)
        return 1

    # Re-sign ad-hoc after install_name_tool edits (required on Apple Silicon)
    for path in sorted(seen_files):
        subprocess.run(["codesign", "--force", "--sign", "-", path], check=True)
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Bundle macOS dylibs for ptyshark release tarballs")
    parser.add_argument("--stage", required=True)
    parser.add_argument("--run-dir", required=True)
    parser.add_argument("--qt-qml-dir", required=True)
    parser.add_argument("--qml-dir", action="append", default=[])
    parser.add_argument("--qt-lib-dir", action="append", default=[])
    args = parser.parse_args()
    return bundle_macos(args.stage, args.run_dir, args.qml_dir, args.qt_qml_dir, args.qt_lib_dir)


if __name__ == "__main__":
    raise SystemExit(main())

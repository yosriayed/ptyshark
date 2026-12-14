#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Universal installer for Wireshark TUI (wstui) on Linux and macOS.
#
# Usage:
#   curl -fsSL https://raw.githubusercontent.com/yosriayed/wireshark-tui/main/install.sh | sh
#
# Environment variables / flags:
#   WIRESHARK_TUI_VERSION / --version <tag>     Release tag to install (default: latest)
#   WIRESHARK_TUI_INSTALL_DIR / --dir <path>    Bundle directory (default: ~/.local/share/wireshark-tui)
#   WIRESHARK_TUI_BIN_DIR / --bin-dir <path>    Symlink directory (default: ~/.local/bin)
#   --from-file <tar.gz>                        Install from a local release tarball
#   --insecure-skip-verify                      Skip SHA-256 checksum verification (not recommended)
#   --uninstall                                 Remove installed wstui bundle and symlink

set -eu

REPO="${WIRESHARK_TUI_REPO:-yosriayed/wireshark-tui}"
VERSION="${WIRESHARK_TUI_VERSION:-latest}"
FROM_FILE=""
UNINSTALL=0
SKIP_VERIFY=0

if [ "$(id -u)" -eq 0 ]; then
    DEFAULT_INSTALL_DIR="/usr/local/lib/wireshark-tui"
    DEFAULT_BIN_DIR="/usr/local/bin"
else
    DEFAULT_INSTALL_DIR="${XDG_DATA_HOME:-${HOME}/.local/share}/wireshark-tui"
    DEFAULT_BIN_DIR="${HOME}/.local/bin"
fi

INSTALL_DIR="${WIRESHARK_TUI_INSTALL_DIR:-${DEFAULT_INSTALL_DIR}}"
BIN_DIR="${WIRESHARK_TUI_BIN_DIR:-${DEFAULT_BIN_DIR}}"

say() {
    printf '%s\n' "$*"
}

err() {
    printf 'error: %s\n' "$*" >&2
    exit 1
}

need_cmd() {
    command -v "$1" >/dev/null 2>&1 || err "required command not found: $1"
}

usage() {
    cat <<EOF
Wireshark TUI (wstui) installer

Usage:
  install.sh [options]

Options:
  --version <tag>          Release tag to install (e.g. v0.1.0; default: latest)
  --dir <path>             Install bundle directory (default: ${DEFAULT_INSTALL_DIR})
  --bin-dir <path>         Symlink directory for wstui (default: ${DEFAULT_BIN_DIR})
  --from-file <path>       Install from a local .tar.gz bundle instead of downloading
  --insecure-skip-verify   Skip SHA-256 verification (not recommended)
  --uninstall              Remove wstui bundle and symlink
  -h, --help               Show this help
EOF
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --version)
            [ "$#" -ge 2 ] || err "--version requires an argument"
            VERSION="$2"
            shift 2
            ;;
        --dir)
            [ "$#" -ge 2 ] || err "--dir requires an argument"
            INSTALL_DIR="$2"
            shift 2
            ;;
        --bin-dir)
            [ "$#" -ge 2 ] || err "--bin-dir requires an argument"
            BIN_DIR="$2"
            shift 2
            ;;
        --from-file)
            [ "$#" -ge 2 ] || err "--from-file requires an argument"
            FROM_FILE="$2"
            shift 2
            ;;
        --insecure-skip-verify)
            SKIP_VERIFY=1
            shift
            ;;
        --uninstall)
            UNINSTALL=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            err "unknown option: $1 (try --help)"
            ;;
    esac
done

if [ "${UNINSTALL}" -eq 1 ]; then
    say "Removing ${BIN_DIR}/wstui and ${INSTALL_DIR}..."
    rm -f "${BIN_DIR}/wstui"
    rm -rf "${INSTALL_DIR}"
    say "wstui uninstalled."
    exit 0
fi

need_cmd tar
need_cmd uname

OS_RAW="$(uname -s)"
ARCH_RAW="$(uname -m)"

case "${OS_RAW}" in
    Linux)  OS="linux" ;;
    Darwin) OS="darwin" ;;
    *)      err "unsupported OS: ${OS_RAW} (Windows currently requires building from source: https://github.com/${REPO}#building-from-source-out-of-tree)" ;;
esac

case "${ARCH_RAW}" in
    x86_64|amd64)  ARCH="x86_64" ;;
    aarch64|arm64) ARCH="arm64" ;;
    *)             err "unsupported architecture: ${ARCH_RAW}" ;;
esac

if [ "${OS}" = "linux" ]; then
    if ldd --version 2>&1 | grep -qi musl; then
        err "musl libc detected; prebuilt Linux bundles require glibc. Please build from source: https://github.com/${REPO}#building-from-source-out-of-tree"
    fi
fi

TMP_DIR="$(mktemp -d)"
cleanup() {
    rm -rf "${TMP_DIR}"
}
trap cleanup EXIT INT TERM

TARBALL_PATH=""
if [ -n "${FROM_FILE}" ]; then
    [ -f "${FROM_FILE}" ] || err "file not found: ${FROM_FILE}"
    TARBALL_PATH="${FROM_FILE}"
    say "Installing wstui from local bundle: ${TARBALL_PATH}"
else
    need_cmd curl

    if [ "${VERSION}" = "latest" ]; then
        say "Resolving latest release from github.com/${REPO}..."
        LATEST_URL="$(curl -fsSLI -o /dev/null -w '%{url_effective}' "https://github.com/${REPO}/releases/latest")"
        VERSION="${LATEST_URL##*/}"
        if [ -z "${VERSION}" ] || [ "${VERSION}" = "latest" ] || [ "${VERSION}" = "releases" ]; then
            err "could not resolve latest release tag for ${REPO}; pass --version <tag>"
        fi
    fi

    ARCHIVE_NAME="wstui-${VERSION}-${OS}-${ARCH}.tar.gz"
    BASE_URL="https://github.com/${REPO}/releases/download/${VERSION}"
    TARBALL_PATH="${TMP_DIR}/${ARCHIVE_NAME}"
    SUMS_PATH="${TMP_DIR}/SHA256SUMS.txt"

    say "Downloading ${ARCHIVE_NAME} (${VERSION})..."
    curl -fsSL --retry 3 -o "${TARBALL_PATH}" "${BASE_URL}/${ARCHIVE_NAME}"

    if [ "${SKIP_VERIFY}" -eq 0 ]; then
        say "Verifying SHA-256 checksum..."
        if ! curl -fsSL --retry 3 -o "${SUMS_PATH}" "${BASE_URL}/SHA256SUMS.txt"; then
            err "could not download SHA256SUMS.txt for ${VERSION}; aborting (pass --insecure-skip-verify to bypass)"
        fi
        EXPECTED="$(awk -v name="${ARCHIVE_NAME}" '$2 == name { print $1; exit }' "${SUMS_PATH}")"
        [ -n "${EXPECTED}" ] || err "no SHA-256 entry found for ${ARCHIVE_NAME} in SHA256SUMS.txt"
        if command -v sha256sum >/dev/null 2>&1; then
            ACTUAL="$(sha256sum "${TARBALL_PATH}" | awk '{print $1}')"
        elif command -v shasum >/dev/null 2>&1; then
            ACTUAL="$(shasum -a 256 "${TARBALL_PATH}" | awk '{print $1}')"
        else
            err "neither sha256sum nor shasum found; cannot verify download integrity (pass --insecure-skip-verify to bypass)"
        fi
        [ "${ACTUAL}" = "${EXPECTED}" ] || err "SHA-256 checksum mismatch for ${ARCHIVE_NAME} (expected ${EXPECTED}, got ${ACTUAL})"
        say "Verified SHA-256 checksum."
    else
        say "WARNING: Skipping SHA-256 checksum verification (--insecure-skip-verify)."
    fi
fi

EXTRACT_DIR="${TMP_DIR}/extract"
mkdir -p "${EXTRACT_DIR}"
tar -xzf "${TARBALL_PATH}" -C "${EXTRACT_DIR}"

# Find top-level directory containing bin/wstui
BUNDLE_ROOT=""
if [ -x "${EXTRACT_DIR}/bin/wstui" ]; then
    BUNDLE_ROOT="${EXTRACT_DIR}"
else
    for d in "${EXTRACT_DIR}"/*; do
        if [ -x "${d}/bin/wstui" ]; then
            BUNDLE_ROOT="${d}"
            break
        fi
    done
fi
[ -n "${BUNDLE_ROOT}" ] || err "archive did not contain bin/wstui"

mkdir -p "$(dirname "${INSTALL_DIR}")" "${BIN_DIR}"
STAGE_TARGET="${INSTALL_DIR}.new.$$"
rm -rf "${STAGE_TARGET}"
mv "${BUNDLE_ROOT}" "${STAGE_TARGET}"
rm -rf "${INSTALL_DIR}"
mv "${STAGE_TARGET}" "${INSTALL_DIR}"

ln -sfn "${INSTALL_DIR}/bin/wstui" "${BIN_DIR}/wstui"

say ""
say "Installed wstui to ${INSTALL_DIR}"
say "Symlinked ${BIN_DIR}/wstui -> ${INSTALL_DIR}/bin/wstui"

case ":${PATH}:" in
    *":${BIN_DIR}:"*) ;;
    *)
        say ""
        say "NOTE: ${BIN_DIR} is not in your PATH. Add it to your shell profile:"
        say "  export PATH=\"${BIN_DIR}:\$PATH\""
        ;;
esac

if [ -x "${INSTALL_DIR}/bin/dumpcap" ]; then
    say ""
    say "Live capture tip (optional — reading pcap files works without privileges):"
    if [ "${OS}" = "linux" ]; then
        say "  sudo setcap cap_net_raw,cap_net_admin+eip \"${INSTALL_DIR}/bin/dumpcap\""
    elif [ "${OS}" = "darwin" ]; then
        say "  Install Wireshark's ChmodBPF package or run: sudo wstui"
    fi
fi

say ""
say "Run 'wstui --version' to verify."

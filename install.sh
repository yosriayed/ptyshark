#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Universal installer for ptyshark on Linux and macOS.
#
# Usage:
#   curl -fsSL https://raw.githubusercontent.com/yosriayed/ptyshark/main/install.sh | sh
#
# Environment variables / flags:
#   PTYSHARK_VERSION / --version <tag>     Release tag to install (default: latest)
#   PTYSHARK_INSTALL_DIR / --dir <path>    Bundle directory (default: ~/.local/share/ptyshark)
#   PTYSHARK_BIN_DIR / --bin-dir <path>    Symlink directory (default: ~/.local/bin)
#   --from-file <tar.gz>                   Install from a local release tarball
#   --insecure-skip-verify                 Skip SHA-256 checksum verification (not recommended)
#   --uninstall                            Remove installed ptyshark bundle and symlink

set -eu

REPO="${PTYSHARK_REPO:-yosriayed/ptyshark}"
VERSION="${PTYSHARK_VERSION:-latest}"
FROM_FILE=""
UNINSTALL=0
SKIP_VERIFY=0
FORCE=0

if [ "$(id -u)" -eq 0 ]; then
    DEFAULT_INSTALL_DIR="/usr/local/lib/ptyshark"
    DEFAULT_BIN_DIR="/usr/local/bin"
else
    DEFAULT_INSTALL_DIR="${XDG_DATA_HOME:-${HOME}/.local/share}/ptyshark"
    DEFAULT_BIN_DIR="${HOME}/.local/bin"
fi

INSTALL_DIR="${PTYSHARK_INSTALL_DIR:-${DEFAULT_INSTALL_DIR}}"
BIN_DIR="${PTYSHARK_BIN_DIR:-${DEFAULT_BIN_DIR}}"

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

normalize_abs_path() {
    target="$1"
    label="$2"
    [ -n "${target}" ] || err "${label} must not be empty"
    case "${target}" in
        /*) abs="${target}" ;;
        *)  abs="$(pwd)/${target}" ;;
    esac
    # Collapse duplicate slashes (including POSIX implementation-defined leading "//").
    while [ "${abs#//}" != "${abs}" ]; do
        abs="/${abs#//}"
    done
    case "/${abs}/" in
        */../*) err "${label} must not contain '..' path segments: ${target}" ;;
    esac
    # Collapse trailing slashes (preserving root "/") and reject "/." or "/.." tails.
    while [ "${abs}" != "/" ] && [ "${abs%/}" != "${abs}" ]; do
        abs="${abs%/}"
    done
    if [ -d "${abs}" ]; then
        abs="$(cd "${abs}" && pwd)"
    else
        parent_dir="$(dirname "${abs}")"
        base_name="$(basename "${abs}")"
        case "${base_name}" in
            .|..) err "${label} must not end in '${base_name}': ${target}" ;;
        esac
        if [ -d "${parent_dir}" ]; then
            abs="$(cd "${parent_dir}" && pwd)/${base_name}"
        fi
    fi
    while [ "${abs}" != "/" ] && [ "${abs%/}" != "${abs}" ]; do
        abs="${abs%/}"
    done
    printf '%s\n' "${abs}"
}

validate_repo_and_version() {
    case "${REPO}" in
        *[!0-9A-Za-z._/-]*|""|*..*|/*|*/)
            err "invalid repository slug '${REPO}' (expected owner/repo)"
            ;;
    esac
    repo_owner="${REPO%%/*}"
    repo_name="${REPO#*/}"
    if [ -z "${repo_owner}" ] || [ -z "${repo_name}" ] || [ "${repo_owner}" = "${REPO}" ] || [ "${repo_name#*/}" != "${repo_name}" ]; then
        err "invalid repository slug '${REPO}' (expected owner/repo)"
    fi
    case "${VERSION}" in
        ""|*[!0-9A-Za-z._+-]*|*..*|/*)
            err "invalid release version tag '${VERSION}'"
            ;;
    esac
}

validate_install_dir() {
    dir="$1"
    case "${dir}" in
        ""|"/"|"/bin"|"/sbin"|"/usr"|"/usr/bin"|"/usr/sbin"|"/usr/lib"|"/usr/lib64"|"/usr/local"|"/usr/local/bin"|"/usr/local/sbin"|"/usr/local/lib"|"/opt"|"/etc"|"/var"|"/tmp"|"/lib"|"/lib64"|"/home"|"/Users"|"/root")
            err "refusing unsafe bundle directory '${dir}' (pass a dedicated directory such as ~/.local/share/ptyshark)"
            ;;
    esac
    if [ -n "${HOME:-}" ]; then
        home_clean="${HOME}"
        while [ "${home_clean}" != "/" ] && [ "${home_clean%/}" != "${home_clean}" ]; do
            home_clean="${home_clean%/}"
        done
        if [ "${dir}" = "${home_clean}" ] || [ "${dir}" = "${home_clean}/.local" ] || [ "${dir}" = "${home_clean}/.local/share" ] || [ "${dir}" = "${home_clean}/.local/bin" ]; then
            err "refusing unsafe bundle directory '${dir}' (pass a dedicated subdirectory such as ${DEFAULT_INSTALL_DIR})"
        fi
    fi
}

usage() {
    cat <<EOF
ptyshark installer

Usage:
  install.sh [options]

Options:
  --version <tag>          Release tag to install (e.g. v0.2.0; default: latest)
  --dir <path>             Install bundle directory (default: ${DEFAULT_INSTALL_DIR})
  --bin-dir <path>         Symlink directory for ptyshark (default: ${DEFAULT_BIN_DIR})
  --from-file <path>       Install from a local .tar.gz bundle instead of downloading
  --force                  Overwrite an existing non-ptyshark install directory
  --insecure-skip-verify   Skip SHA-256 verification (not recommended)
  --uninstall              Remove ptyshark bundle and symlink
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
        --force)
            FORCE=1
            shift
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

INSTALL_DIR="$(normalize_abs_path "${INSTALL_DIR}" "install directory")"
BIN_DIR="$(normalize_abs_path "${BIN_DIR}" "bin directory")"
validate_install_dir "${INSTALL_DIR}"
[ "${BIN_DIR}" != "/" ] || err "refusing unsafe bin directory '/'"
[ "${INSTALL_DIR}" != "${BIN_DIR}" ] || err "install directory and bin directory must be distinct (${INSTALL_DIR})"

if [ "${UNINSTALL}" -eq 1 ]; then
    if [ -e "${INSTALL_DIR}" ] && [ ! -e "${INSTALL_DIR}/bin/ptyshark" ] && [ ! -e "${INSTALL_DIR}/bin/qt.conf" ]; then
        err "refusing to remove '${INSTALL_DIR}': does not look like a ptyshark bundle (missing bin/ptyshark)"
    fi
    say "Removing ${INSTALL_DIR}..."
    if [ -L "${BIN_DIR}/ptyshark" ]; then
        link_target="$(readlink "${BIN_DIR}/ptyshark" 2>/dev/null || true)"
        case "${link_target}" in
            "${INSTALL_DIR}/"*|"${INSTALL_DIR}/bin/ptyshark")
                say "Removing symlink ${BIN_DIR}/ptyshark..."
                rm -f "${BIN_DIR}/ptyshark"
                ;;
            *)
                say "Keeping ${BIN_DIR}/ptyshark (points to '${link_target}', outside '${INSTALL_DIR}')."
                ;;
        esac
    elif [ -e "${BIN_DIR}/ptyshark" ]; then
        say "Keeping ${BIN_DIR}/ptyshark (not a symlink to '${INSTALL_DIR}')."
    fi
    rm -rf "${INSTALL_DIR}"
    say "ptyshark uninstalled."
    exit 0
fi

if [ -d "${INSTALL_DIR}" ] && [ -n "$(ls -A "${INSTALL_DIR}" 2>/dev/null)" ]; then
    if [ ! -e "${INSTALL_DIR}/bin/ptyshark" ] && [ ! -e "${INSTALL_DIR}/bin/qt.conf" ] && [ "${FORCE}" -ne 1 ]; then
        err "refusing to overwrite non-empty directory '${INSTALL_DIR}' that does not look like an existing ptyshark bundle (pass --force to override)"
    fi
fi

validate_repo_and_version

need_cmd tar
need_cmd uname

OS_RAW="$(uname -s)"
ARCH_RAW="$(uname -m)"

case "${OS_RAW}" in
    Linux)  OS="linux" ;;
    Darwin) OS="darwin" ;;
    *)      err "unsupported OS: ${OS_RAW} (Windows currently requires building from source: https://github.com/${REPO}#building-from-source)" ;;
esac

case "${ARCH_RAW}" in
    x86_64|amd64)  ARCH="x86_64" ;;
    aarch64|arm64) ARCH="arm64" ;;
    *)             err "unsupported architecture: ${ARCH_RAW}" ;;
esac

if [ "${OS}" = "darwin" ] && [ "${ARCH}" = "x86_64" ]; then
    if [ "$(sysctl -n sysctl.proc_translated 2>/dev/null || printf '0')" = "1" ]; then
        say "Detected Rosetta 2 shell on Apple Silicon; selecting native darwin-arm64 bundle."
        ARCH="arm64"
    else
        err "prebuilt macOS bundles currently target Apple Silicon (arm64) only. On Intel Macs, please build from source: https://github.com/${REPO}#building-from-source"
    fi
fi

if [ "${OS}" = "linux" ]; then
    if ldd --version 2>&1 | grep -qi musl; then
        err "musl libc detected; prebuilt Linux bundles require glibc. Please build from source: https://github.com/${REPO}#building-from-source"
    fi
fi

TMP_DIR="$(mktemp -d)"
STAGE_TARGET=""
BACKUP_DIR=""
cleanup() {
    rm -rf "${TMP_DIR}"
    if [ -n "${STAGE_TARGET}" ] && [ -e "${STAGE_TARGET}" ]; then
        rm -rf "${STAGE_TARGET}"
    fi
    if [ -n "${BACKUP_DIR}" ] && [ -e "${BACKUP_DIR}" ]; then
        if [ ! -e "${INSTALL_DIR}" ]; then
            mv "${BACKUP_DIR}" "${INSTALL_DIR}" 2>/dev/null || true
        else
            rm -rf "${BACKUP_DIR}"
        fi
    fi
}
trap cleanup EXIT INT TERM

TARBALL_PATH=""
if [ -n "${FROM_FILE}" ]; then
    [ -f "${FROM_FILE}" ] || err "file not found: ${FROM_FILE}"
    TARBALL_PATH="${FROM_FILE}"
    say "Installing ptyshark from local bundle: ${TARBALL_PATH}"
else
    need_cmd curl

    if [ "${VERSION}" = "latest" ]; then
        say "Resolving latest release from github.com/${REPO}..."
        LATEST_URL="$(curl --proto '=https' --tlsv1.2 -fsSLI -o /dev/null -w '%{url_effective}' "https://github.com/${REPO}/releases/latest")"
        VERSION="${LATEST_URL##*/}"
        if [ -z "${VERSION}" ] || [ "${VERSION}" = "latest" ] || [ "${VERSION}" = "releases" ]; then
            err "could not resolve latest release tag for ${REPO}; pass --version <tag>"
        fi
        validate_repo_and_version
    fi

    BASE_URL="https://github.com/${REPO}/releases/download/${VERSION}"
    SUMS_PATH="${TMP_DIR}/SHA256SUMS.txt"
    ARCHIVE_NAME=""
    EXPECTED=""

    if curl --proto '=https' --tlsv1.2 -fsSL --retry 3 -o "${SUMS_PATH}" "${BASE_URL}/SHA256SUMS.txt"; then
        MATCH="$(awk -v ver="${VERSION}" -v os="${OS}" -v arch="${ARCH}" '{
            sub(/\r$/, "")
            file = $2
            sub(/^\*/, "", file)
            if ($1 !~ /^[0-9a-fA-F]{64}$/ || file == "" || index(file, "/") > 0 || index(file, "..") > 0) {
                next
            }
            legacy = "ptyshark-" ver "-" os "-" arch ".tar.gz"
            ws_prefix = "ptyshark-" ver "-ws"
            ws_suffix = "-" os "-" arch ".tar.gz"
            if (index(file, ws_prefix) == 1 &&
                length(file) > length(ws_prefix) + length(ws_suffix) &&
                substr(file, length(file) - length(ws_suffix) + 1) == ws_suffix) {
                ws_tag = substr(file, length(ws_prefix) + 1, length(file) - length(ws_prefix) - length(ws_suffix))
                if (ws_tag ~ /^[0-9A-Za-z._-]+$/) {
                    ws_match = tolower($1) " " file
                }
            } else if (file == legacy) {
                legacy_match = tolower($1) " " file
            }
        }
        END {
            if (ws_match != "") {
                print ws_match
            } else if (legacy_match != "") {
                print legacy_match
            }
        }' "${SUMS_PATH}")"
        if [ -n "${MATCH}" ]; then
            EXPECTED="${MATCH%% *}"
            ARCHIVE_NAME="${MATCH#* }"
        elif [ "${SKIP_VERIFY}" -eq 0 ]; then
            err "no release archive entry found for ${VERSION} (${OS}-${ARCH}) in SHA256SUMS.txt"
        fi
    elif [ "${SKIP_VERIFY}" -eq 0 ]; then
        err "could not download SHA256SUMS.txt for ${VERSION}; aborting (pass --insecure-skip-verify to bypass)"
    fi

    if [ -z "${ARCHIVE_NAME}" ]; then
        say "WARNING: Could not discover exact Wireshark-tagged archive name from SHA256SUMS.txt; trying legacy filename."
        ARCHIVE_NAME="ptyshark-${VERSION}-${OS}-${ARCH}.tar.gz"
    fi

    TARBALL_PATH="${TMP_DIR}/${ARCHIVE_NAME}"

    say "Downloading ${ARCHIVE_NAME} (${VERSION})..."
    curl --proto '=https' --tlsv1.2 -fsSL --retry 3 -o "${TARBALL_PATH}" "${BASE_URL}/${ARCHIVE_NAME}"

    if [ "${SKIP_VERIFY}" -eq 0 ]; then
        say "Verifying SHA-256 checksum..."
        if command -v sha256sum >/dev/null 2>&1; then
            ACTUAL="$(sha256sum "${TARBALL_PATH}" | awk '{print tolower($1)}')"
        elif command -v shasum >/dev/null 2>&1; then
            ACTUAL="$(shasum -a 256 "${TARBALL_PATH}" | awk '{print tolower($1)}')"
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
if tar --version 2>/dev/null | grep -qi 'GNU tar'; then
    tar --no-same-owner -xzf "${TARBALL_PATH}" -C "${EXTRACT_DIR}"
else
    tar -xzf "${TARBALL_PATH}" -C "${EXTRACT_DIR}"
fi

# Find top-level directory containing bin/ptyshark
BUNDLE_ROOT=""
if [ -x "${EXTRACT_DIR}/bin/ptyshark" ]; then
    BUNDLE_ROOT="${EXTRACT_DIR}"
else
    for d in "${EXTRACT_DIR}"/*; do
        if [ -x "${d}/bin/ptyshark" ]; then
            BUNDLE_ROOT="${d}"
            break
        fi
    done
fi
[ -n "${BUNDLE_ROOT}" ] || err "archive did not contain bin/ptyshark"

if [ "$(id -u)" -eq 0 ]; then
    chown -R 0:0 "${BUNDLE_ROOT}"
fi

INSTALL_PARENT="$(dirname "${INSTALL_DIR}")"
INSTALL_BASE="$(basename "${INSTALL_DIR}")"
mkdir -p "${INSTALL_PARENT}" "${BIN_DIR}"
STAGE_TARGET="${INSTALL_PARENT}/.${INSTALL_BASE}.new.$$"
BACKUP_DIR="${INSTALL_PARENT}/.${INSTALL_BASE}.old.$$"
rm -rf "${STAGE_TARGET}" "${BACKUP_DIR}"
mv "${BUNDLE_ROOT}" "${STAGE_TARGET}"
if [ -e "${INSTALL_DIR}" ]; then
    mv "${INSTALL_DIR}" "${BACKUP_DIR}"
fi
mv "${STAGE_TARGET}" "${INSTALL_DIR}"
STAGE_TARGET=""
if [ -e "${BACKUP_DIR}" ]; then
    rm -rf "${BACKUP_DIR}"
    BACKUP_DIR=""
fi

ln -sfn "${INSTALL_DIR}/bin/ptyshark" "${BIN_DIR}/ptyshark"

say ""
say "Installed ptyshark to ${INSTALL_DIR}"
say "Symlinked ${BIN_DIR}/ptyshark -> ${INSTALL_DIR}/bin/ptyshark"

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
        say "  Option 1: Run 'sudo ptyshark' when performing live captures."
        say "  Option 2: Install your distribution's dumpcap (e.g. wireshark-common / wireshark-cli)"
        say "            so non-root live capture works via the system dumpcap binary."
        if [ "$(id -u)" -eq 0 ] && command -v patchelf >/dev/null 2>&1; then
            say "  Option 3 (isolated literal RPATH for bundled dumpcap under Linux AT_SECURE):"
            say "    patchelf --force-rpath --set-rpath \"${INSTALL_DIR}/lib\" \"${INSTALL_DIR}/bin/dumpcap\""
            say "    setcap cap_net_raw,cap_net_admin+eip \"${INSTALL_DIR}/bin/dumpcap\""
        fi
    elif [ "${OS}" = "darwin" ]; then
        say "  Install Wireshark's ChmodBPF package or run: sudo ptyshark"
    fi
fi

say ""
say "Run 'ptyshark --version' to verify."

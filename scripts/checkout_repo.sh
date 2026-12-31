#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Fetch a git repository at a specific branch, tag, or commit SHA into a clean
# destination directory (supports shallow SHA fetches with full fallback).
#
# Usage:
#   scripts/checkout_repo.sh <url> <ref> <dest_dir>
set -euo pipefail

if [[ "$#" -ne 3 ]]; then
    echo "Usage: $0 <url> <ref> <dest_dir>" >&2
    exit 2
fi

URL="$1"
REF="$2"
DEST="$3"

case "${DEST}" in
    ""|"/"|"."|".."|"${HOME:-/nonexistent}")
        echo "Error: refusing unsafe checkout destination '${DEST}'" >&2
        exit 2
        ;;
esac
if [[ "${DEST}" == */.. || "${DEST}" == */../* || "${DEST}" == ../* ]]; then
    echo "Error: checkout destination must not contain '..' segments: '${DEST}'" >&2
    exit 2
fi
if [[ -e "${DEST}" && ! -d "${DEST}/.git" ]]; then
    echo "Error: refusing to remove existing non-git path '${DEST}'" >&2
    exit 2
fi

rm -rf "${DEST}"
mkdir -p "$(dirname "${DEST}")"

is_hex_sha() {
    [[ "$1" =~ ^[0-9a-fA-F]{40}$ ]]
}

if ! is_hex_sha "${REF}"; then
    if git clone --depth 1 --branch "${REF}" "${URL}" "${DEST}" 2>/dev/null; then
        exit 0
    fi
    rm -rf "${DEST}"
fi

git init "${DEST}"
git -C "${DEST}" remote add origin "${URL}"
if git -C "${DEST}" fetch --depth 1 origin "${REF}" 2>/dev/null; then
    git -C "${DEST}" checkout --detach FETCH_HEAD
    exit 0
fi

# Fallback for remotes that disallow shallow fetch by raw SHA
git -C "${DEST}" fetch origin
git -C "${DEST}" checkout --detach "${REF}"

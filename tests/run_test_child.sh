#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Minimal interactive child helper for headless QmlTui.PtyView scenario tests.
printf 'PTY_RUN_READY\n'
if [ -n "${SSLKEYLOGFILE:-}" ] && [ -f "${SSLKEYLOGFILE}" ]; then
    printf 'KEYLOG_OK=YES\n'
else
    printf 'KEYLOG_OK=NO\n'
fi
case "${NODE_OPTIONS:-}" in
    *--tls-keylog=*) printf 'NODE_OK=YES\n' ;;
    *) printf 'NODE_OK=NO\n' ;;
esac
IFS= read -r line || exit 0
printf 'GOT_LINE=%s\n' "${line}"

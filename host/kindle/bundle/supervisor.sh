#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# stdin is the reader-owned lifetime pipe. Never trace this script.
set -eu
umask 077
[ "$#" -eq 0 ] || exit 2
state=${BOOKSYNC_PRIVATE_DIR:-/var/local/booksync}
[ "$state" = /var/local/booksync ] || exit 3
[ -d "$state" ] && [ ! -L "$state" ] || exit 3
IFS= read -r bundle < "$state/bundle.path"
case "$bundle" in /mnt/us/*) ;; *) exit 3 ;; esac
[ -d "$bundle" ] && [ ! -L "$bundle" ] || exit 3
cd "$bundle"
sha256sum -c SHA256SUMS >/dev/null 2>&1 || exit 3
export TS_NO_LOGS_NO_SUPPORT=true
exec "$bundle/bin/booksyncd" --supervise

#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
umask 077
[ "$#" -eq 0 ] && [ "$(id -u)" = 0 ] || { printf '%s\n' 'Run from a root Kindle terminal with no arguments.' >&2; exit 3; }
bundle=$(CDPATH= cd -P -- "$(dirname -- "$0")" && pwd)
cd "$bundle"
sha256sum -c SHA256SUMS >/dev/null 2>&1 || { printf '%s\n' 'Bundle checksum check failed.' >&2; exit 3; }
state=/var/local/booksync
[ -d "$state" ] && [ ! -L "$state" ] || exit 3
BOOKSYNC_PRIVATE_DIR="$state" "$bundle/bin/booksyncd" --idle-check >/dev/null 2>&1 || { printf '%s\n' 'Exit KOReader completely before uninstalling.' >&2; exit 3; }
live=/mnt/us/koreader/plugins/orbit.koplugin
[ ! -L "$live" ] || exit 3
# Remove only installed code listed in our private manifest. Preserve unknown
# files and all KOReader settings, book sidecars, journals and book directories.
while IFS= read -r relative; do
    case "$relative" in ''|/*|..|../*|*/../*|*/..) exit 3 ;; esac
    [ -f "$live/$relative" ] || [ -L "$live/$relative" ] || continue
    rm -f -- "$live/$relative"
done < "$state/plugin-files"
if [ -d "$live" ]; then find "$live" -depth -type d -exec rmdir '{}' \; 2>/dev/null || :; fi
backup=/mnt/us/koreader/plugins/orbit.koplugin.booksync-backup
if [ -d "$backup" ] && [ ! -L "$backup" ]; then
    [ ! -e "$live" ] || mv "$live" /mnt/us/koreader/plugins/orbit.koplugin.booksync-kept
    mv "$backup" "$live"
fi
rm -f "$state/runtime/booksync-supervisor" "$state/plugin-files"
printf '%s\n' 'Uninstalled. Books, reading settings, sidecars, private journals and pairing state were kept.'
printf '%s\n' 'You may now delete the copied bundle folder from user storage.'

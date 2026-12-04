#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
umask 077
fail() { printf '%s\n' "$1" >&2; exit 3; }
[ "$(id -u)" = 0 ] || fail 'Run this from a root terminal on the Kindle.'
[ "$#" -le 1 ] || fail 'Supply only the hardware identity file path.'
bundle=$(CDPATH= cd -P -- "$(dirname -- "$0")" && pwd)
case "$bundle" in /mnt/us/*) ;; *) fail 'Copy this complete folder to Kindle user storage first.' ;; esac
cd "$bundle"
sha256sum -c SHA256SUMS >/dev/null 2>&1 || fail 'Bundle checksum check failed.'
[ -r "$bundle/plugin/orbit.koplugin/kindle/native.lua" ] || fail 'This plugin snapshot has no native Kindle loader. Rebuild the paired bundle after integration.'
# This is a rejection floor, not a claim that later kernels support every syscall.
kernel=$(uname -r)
major=${kernel%%.*}; rest=${kernel#*.}; minor=${rest%%.*}
case "$major:$minor" in *[!0-9:]*|:*) fail 'Kernel version could not be checked.' ;; esac
[ "$major" -gt 3 ] || { [ "$major" -eq 3 ] && [ "$minor" -ge 2 ]; } || fail 'This kernel is too old for the bundled Tailscale. Installation stopped.'
"$bundle/bin/tailscaled" --version >/dev/null 2>&1 || fail 'The bundled Tailscale cannot start on this Kindle.'
identity=${1:-/proc/usid}
[ -r "$identity" ] && [ ! -L "$identity" ] || fail 'A readable, protected hardware identity source is required.'
[ -d /var/local ] && [ ! -L /var/local ] || fail 'The private Kindle partition is unavailable.'
kind=$(awk '$2=="/var/local" {print $3}' /proc/mounts)
case "$kind" in ext2|ext3|ext4) ;; *) fail 'The private partition is not a verified Unix filesystem.' ;; esac
free=$(df -Pk /var/local | awk 'END {print $4}')
[ "$free" -ge 8192 ] || fail 'The private partition needs at least 8 MiB free.'
state=/var/local/booksync
[ ! -L "$state" ] || fail 'Private state must not be a symlink.'
mkdir -p "$state"
[ "$(stat -c %u "$state")" = 0 ] || fail 'Private state has the wrong owner.'
chmod 700 "$state"
for sub in runtime supervision tailscale; do
    [ ! -L "$state/$sub" ] || fail 'A private directory is a symlink.'
    mkdir -p "$state/$sub"; chmod 700 "$state/$sub"
done
BOOKSYNC_PRIVATE_DIR="$state" "$bundle/bin/booksyncd" --idle-check >/dev/null 2>&1 || fail 'Exit KOReader completely before installing.'
books=/mnt/us/documents/BookSync
mkdir -p "$books"
# Configuration contains paths and the dedicated loopback proxy only.
# Existing credentials, node identity and reading journals stay in the private area.
printf '%s\n' "$state" "$books" "$identity" "$bundle/certs/roots.pem" 127.0.0.1 1055 > "$state/daemon.conf.new"
chmod 600 "$state/daemon.conf.new"; mv "$state/daemon.conf.new" "$state/daemon.conf"
printf '%s\n' "$bundle" > "$state/bundle.path.new"
chmod 600 "$state/bundle.path.new"; mv "$state/bundle.path.new" "$state/bundle.path"
cp "$bundle/supervisor.sh" "$state/runtime/booksync-supervisor.new"
chmod 700 "$state/runtime/booksync-supervisor.new"; mv "$state/runtime/booksync-supervisor.new" "$state/runtime/booksync-supervisor"
plugins=/mnt/us/koreader/plugins
[ -d "$plugins" ] && [ ! -L "$plugins" ] || fail 'Install KOReader in its normal Kindle folder first.'
live=$plugins/orbit.koplugin
backup=$plugins/orbit.koplugin.booksync-backup
stage=$plugins/orbit.koplugin.booksync-new
[ ! -e "$stage" ] || fail 'A previous installation stage exists; keep it for review before retrying.'
if [ -e "$live" ]; then
    [ ! -e "$backup" ] || fail 'An earlier plugin backup exists; uninstall the previous bundle first.'
    [ ! -L "$live" ] || fail 'The existing plugin is a symlink.'
fi
cp -R "$bundle/plugin/orbit.koplugin" "$stage"
if [ -e "$live" ]; then mv "$live" "$backup"; fi
if ! mv "$stage" "$live"; then
    [ ! -d "$backup" ] || mv "$backup" "$live"
    fail 'Plugin installation stopped; the previous plugin was restored.'
fi
# Public derived descriptor only; the daemon regenerates it for this paired version.
[ ! -L "$state/bootstrap.literal" ] || fail 'The public descriptor is a symlink.'
rm -f "$state/bootstrap.literal"
cp "$bundle/PLUGIN_FILES" "$state/plugin-files.new"
chmod 600 "$state/plugin-files.new"; mv "$state/plugin-files.new" "$state/plugin-files"
printf '%s\n' 'Installed. Open KOReader with Wi-Fi connected. Books and reading data were kept.'

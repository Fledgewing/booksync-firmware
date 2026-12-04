# Kindle test-bundle technical notes — @TARGET@

Plugin source commit: `@PLUGIN_SHA@` (committed archive, not working-tree files).
Product identity: `@PRODUCT@`.
Daemon: @DAEMON_BYTES@ bytes, static and stripped.
Tailscale: 1.106.4, unchanged from the already-local official ARM archive.
See BUILD.json for source hashes and SHA256SUMS for bundle checksums.

@READINESS@

## Package selection

The owner's check `cat /mnt/us/koreader/git-rev` uses KOReader's installed build
identity. Its Makefile writes `$(VERSION)_$(DIST)` into that file; the suffix
identifies the installed target. This is distinct from stable/nightly, which
is an update channel, not a CPU target. If the output does not identify
kindlehf or kindlepw2, ask for the complete output instead of guessing.
Source: [KOReader Makefile](https://github.com/koreader/koreader/blob/master/Makefile),
install recipe writing git-rev; [OTA manager](https://github.com/koreader/koreader/blob/master/frontend/ui/otamanager.lua)
separates model and channel. This check does not download or update KOReader.

## Current pairing integration

The owner instructions describe the intended BookSync Settings → Private
connection QR flow. The plugin worker is adding that action. This documentation
refresh retains the existing plugin snapshot; it does not include that future
integration. The bundle must be rebuilt with the new committed plugin before
that flow is ready for owner testing. `qr_view_integration_verified` remains
false in BUILD.json. If the action is absent, stop rather than using a shell
login command that might expose a login URL.

## Runtime, security and acceptance

The installer checks bundle hashes, kernel rejection floor, executable startup,
private Unix storage and free space. Those checks are unchanged. It proposes
`/proc/usid` as the hardware identity source. That file and the private mount
must be verified on each model. A different independently verified protected
identity source may be supplied as the installer's single argument; a copied
serial file or a display name is not acceptable.

Kernels below 3.2 fail the inherited modern Go rejection floor. Passing that
check does not prove compatibility with the exact bundled Go 1.27.4 runtime;
its complete supported-kernel floor has not been independently verified here.
The installer also runs the actual bundled tailscaled --version and stops on
failure. Actual ARM ABI, syscall, RAM and networking acceptance remain untested.

Private state is under `/var/local/booksync`, outside USB storage, with owned
0700 directories and 0600 files. Books go in `/mnt/us/documents/BookSync`.
The vault holds the adapter-derived KOReader sync credential; the password is
transient. There is no App Attest bypass. Hardware binding and mount privacy
still require model acceptance. Root applications are not isolated from each other.

The supervisor starts userspace tailscaled only while the reader session has
an existing network route. Its SOCKS5 listener is on 127.0.0.1:1055; state and
control socket are private. The reader owns Wi-Fi and suspend. Lifetime-pipe
EOF or termination stops and reaps owned children. Linux parent-death signaling
and bounded restart/backoff limit orphaned processes. Native suspend cleanup
still requires on-device verification. Child stdout/stderr are discarded.

Pairing uses the protected local API. `network.pair` returns a transient login
URL only over Library IPC for the QR view; `network.status` excludes it.
Never print or retain a login URL, key or credential in shell arguments,
environment, logs or support exports.

## Reading data and limits

Captures retain the complete bounded native locator and revision before
acknowledgement. Reconnect retries use the existing single sync owner. A remote
write with an unknown outcome stays retained for review; it is not blindly
resent. Oversized captures are refused without truncation or eviction.

Downloads have one active operation. Its current handle is retained per account
across restart; a new operation replaces it. Partial and completed files survive.
An explicitly resumed partial may restart from zero because cross-restart HTTP
range validators are not retained. Advanced operations return `unsupported`.

Uninstall removes installed code and launcher, restores an earlier plugin
backup when present, and preserves unknown plugin files. Books, KOReader settings,
reading sidecars, journals, encrypted vault and paired node identity stay.
It does not revoke a node remotely. Never manually delete owner.lock files.

No device-tested release, supported model matrix or native memory budget is
claimed. Test download/open, progress across Wi-Fi loss and restart, suspend,
exit cleanup and USB invisibility of private files on each model. No EPUB cache
reset is needed.

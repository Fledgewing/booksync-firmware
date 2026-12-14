# BookSync for Kindle

This is a test build of BookSync for KOReader.

## Before you start

You need a jailbroken Kindle with KOReader, a terminal such as kterm, Wi-Fi,
and a phone to scan the connection QR code. Back up your books and KOReader settings.

## 1. Check the kernel

In the Kindle terminal, run:

```sh
uname -r
```

Send me the complete result and your Kindle model before installing.
**If it starts with `2.`, `3.0` or `3.1`, stop: this Kindle can't run Tailscale.**
For other results, continue once I've confirmed which bundle to use.

## 2. Copy the folder

For the PW11/Oasis and older Paperwhite targets in this bundle, check the
loader in the Kindle terminal:

```sh
ls /lib/ld-linux-armhf.so.3
```

If the file exists, use `kindlehf`. If it is missing, use `kindlepw2`.
This follows KOReader's own loader check; it does not establish support for
older Kindle families or override the kernel check above.

Copy the complete chosen folder to the Kindle's USB drive and rename it
`booksync-r2`. It should contain `install.sh` directly inside it.
Safely eject the Kindle and disconnect USB.

## 3. Install

Exit KOReader completely. Open the terminal and run:

```sh
cd /mnt/us/booksync-r2
sh install.sh
```

If it reports an error, stop and send me the message.

## 4. Connect and sign in

Turn on Wi-Fi and open KOReader → BookSync → Settings → **Private connection**.
Scan the QR code with your phone and finish connecting Tailscale. Then return
to BookSync and open **Your server → Sync login** and save your KOReader sync credentials.
Full server-account sign-in and statistics are not available in this test build.

## 5. Try it

Refresh your library, search for a book, and download a small EPUB. Open it,
read a few pages and close it. Check that your reading progress reaches your
other reader. Try turning Wi-Fi off and back on, restarting KOReader, and putting
the Kindle to sleep and waking it. Tell me what worked and any error you saw.

## Uninstall

Exit KOReader completely, then run:

```sh
cd /mnt/us/booksync-r2
sh uninstall.sh
```

Your books, settings and reading data stay on the Kindle. You can then delete
the `booksync-r2` folder from the USB drive.

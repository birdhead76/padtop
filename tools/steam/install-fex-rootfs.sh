#!/bin/sh
# x86-64 Ubuntu 24.04 files for the FEX that Steam downloads by itself.
# Without them x86 games stop right after "Play" (RootFS path doesn't exist).
# Needs: sudo apt install curl xxhash squashfs-tools libgtk2.0-0t64
set -eu
D=${1:-/data/steam/fex-rootfs}
URL=https://rootfs.fex-emu.gg/Ubuntu_24_04/2026-08-11/Ubuntu_24_04.sqsh
HASH=3517e0e5ea25a473	# XXH3 from https://rootfs.fex-emu.gg/RootFS_links.json
[ ! -e "$D/Ubuntu_24_04" ] || { echo "$D/Ubuntu_24_04 already exists" >&2; exit 1; }
mkdir -p "$D"
cd "$D"
curl -fL --retry 3 -o rootfs.sqsh "$URL"
xxhsum -H3 rootfs.sqsh | grep -q "$HASH" || { echo "hash mismatch" >&2; exit 1; }
unsquashfs -q -no-xattrs -d Ubuntu_24_04 rootfs.sqsh
rm rootfs.sqsh
sudo mkdir -p /usr/share/guestos
sudo ln -sfn "$D/Ubuntu_24_04" /usr/share/guestos/fex-mesa

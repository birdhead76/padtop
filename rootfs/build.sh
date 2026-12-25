#!/bin/bash
# Ubuntu 26.04 arm64 rootfs 이미지(ext4, LABEL=tbroot)를 만든다. 관리자 권한과 실제 장치는 쓰지 않는다.
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); W=$H/work; mkdir -p "$W"; chmod 777 "$W"
umask 022
if [ ! -s "$H/login.txt" ]; then (umask 077; echo "pad $(openssl rand -hex 4)" > "$H/login.txt"); fi
S=$(mktemp -d); trap 'rm -rf "$S"' EXIT
cp -a "$H/overlay/." "$S/"
mkdir -p "$S/usr/lib/firmware/updates" "$S/usr/lib/modules" "$S/root"
cp -a "$H/../kernel/modroot/lib/modules/." "$S/usr/lib/modules/"
cp -r "$H/../firmware/tree/." "$S/usr/lib/firmware/updates/"
cp "$H/../firmware/raw/vendor/tfa98xx_QS.cnt" "$S/usr/lib/firmware/updates/lenovo/tb371fc/tfa98xx.cnt"
"$H/pad-parts.sh" "$S"
chmod -R u=rwX,go=rX "$S"; [ ! -e "$S/etc/pad-bdaddr" ] || chmod 600 "$S/etc/pad-bdaddr"; chmod 755 "$S"/usr/local/bin/* ; chmod 700 "$S/root"
chmod 600 "$S"/etc/NetworkManager/system-connections/*
awk '{print $2}' "$H/login.txt" | openssl passwd -6 -stdin > "$S/root/.pwhash"
tar -C "$S" --owner=0 --group=0 --numeric-owner -cf "$W/overlay.tar" .
chmod 600 "$W/overlay.tar"
M=http://ports.ubuntu.com/ubuntu-ports
C="main universe restricted multiverse"
rm -f "$W/root.tar"
mmdebstrap --mode=unshare --arch=arm64 --variant=important --format=tar \
	--keyring=/usr/share/keyrings/ubuntu-archive-keyring.gpg \
	--include="$(tr -s ' \n' ',,' < "$H/packages.txt" | sed 's/,$//')" \
	--setup-hook='mkdir -p "$1/etc/apt/preferences.d"' \
	--setup-hook="upload $H/overlay/etc/apt/preferences.d/no-ubuntu-kernel /etc/apt/preferences.d/no-ubuntu-kernel" \
	--customize-hook="tar-in $W/overlay.tar /" \
	--customize-hook="sh $H/customize.sh \"\$1\"" \
	resolute "$W/root.tar" \
	"deb $M resolute $C" "deb $M resolute-updates $C" "deb $M resolute-security $C"
rm -f "$W/overlay.tar" "$W/tbroot.img"
chmod 644 "$W/root.tar"
mmdebstrap --unshare-helper sh -euc '
	cd "$1"; mkdir r; tar -C r --xattrs --xattrs-include="*" --numeric-owner --exclude="./dev/*" -xpf root.tar
	k=$(du -sk r | cut -f1); mke2fs -q -t ext4 -L tbroot -d r tbroot.img $((k * 5 / 4 + 524288))k
	dpkg-query --admindir=r/var/lib/dpkg -W > packages.list; rm -rf r' sh "$W"
rm -f "$W/root.tar"
e2fsck -fn "$W/tbroot.img" | tail -2
ls -l "$W"; echo BUILD-OK

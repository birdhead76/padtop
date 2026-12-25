#!/bin/bash
# 우분투 mutter에 터치 검사 한 줄을 더해 arm64 패키지를 만든다. 결과: out/*.deb  (관리자 권한 없음, qemu)
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); V=50.1-0ubuntu2.6; W=$(mktemp -d /var/tmp/mut.XXXX); chmod 777 "$W"; trap 'rm -rf "$W"' EXIT
(cd "$H/dl" && for f in mutter_50.1.orig.tar.xz mutter_$V.debian.tar.xz; do grep -A3 '^Checksums-Sha256' mutter_$V.dsc | awk -v f=$f '$3==f{print $1"  "f}' | sha256sum -c; done)
mkdir "$W/src"; tar -xf "$H/dl/mutter_50.1.orig.tar.xz" -C "$W/src" --strip-components=1; tar -xf "$H/dl/mutter_$V.debian.tar.xz" -C "$W/src"
for p in pad-touch-null-focus-surface.patch pad-scale-tenths.patch; do cp "$H/$p" "$W/src/debian/patches/"; echo $p >> "$W/src/debian/patches/series"; done
{ printf 'mutter (%s+pad2) resolute; urgency=medium\n\n  * TB371FC: do not crash on a touch whose surface is gone.\n  * Offer 230%% scale (tenths).\n\n -- TB371FC local <root@localhost>  Thu, 24 Dec 2026 22:10:00 +0900\n\n' $V; cat "$W/src/debian/changelog"; } > "$W/c"; mv "$W/c" "$W/src/debian/changelog"
(cp -r "$W/src" "$W/t"; cd "$W/t"; grep -vE '^(#|$)' debian/patches/series | while read -r p; do patch -s -p1 -F0 < "debian/patches/$p" || patch -s -p1 < "debian/patches/$p"; done; grep -A12 '^touch_can_grab_surface' src/wayland/meta-wayland-touch.c)
tar -C "$W" -cf "$W/src.tar" src; mkdir -p "$H/out"
M=http://ports.ubuntu.com/ubuntu-ports; C="main universe"
mmdebstrap --mode=unshare --arch=arm64 --variant=buildd --format=null --keyring=/usr/share/keyrings/ubuntu-archive-keyring.gpg \
	--customize-hook='mkdir -p "$1/b"' --customize-hook="tar-in $W/src.tar /b" \
	--customize-hook='chroot "$1" sh -euc "cd /b/src; export DEBIAN_FRONTEND=noninteractive; apt-get -y --no-install-recommends -P nocheck build-dep ./; DEB_BUILD_OPTIONS=\"nocheck parallel=32\" dpkg-buildpackage -b -uc -us -Pnocheck || echo PACK-FAILED-IN-QEMU"' \
	--customize-hook='tar -C "$1/b/src/debian" -cf '"$W"'/out.tar libmutter-18-0 mutter-common mutter-common-bin gir1.2-mutter-18' resolute - "deb $M resolute $C" "deb $M resolute-updates $C" "deb $M resolute-security $C"
# qemu 안의 tar는 openat2 등을 못 써서 dpkg-deb가 실패한다. 묶는 것만 서버에서 한다.
mkdir "$W/p"; tar -xf "$W/out.tar" -C "$W/p"; rm -f "$H"/out/*.deb
for p in libmutter-18-0 mutter-common mutter-common-bin gir1.2-mutter-18; do test -s "$W/p/$p/DEBIAN/control"; dpkg-deb --root-owner-group -Zxz --build "$W/p/$p" "$H/out/"; done
ls -l "$H/out"; echo BUILD-OK

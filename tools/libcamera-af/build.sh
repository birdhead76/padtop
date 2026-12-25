#!/bin/bash
# base.tar(arm64 빌드 환경)는 처음 한 번만 만든다. 다시 만들려면 지우고 실행.
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); M=http://ports.ubuntu.com/ubuntu-ports; W=$(mktemp -d /var/tmp/lca.XXXX); chmod 777 $W
trap 'mmdebstrap --unshare-helper rm -rf $W/root || true; rm -rf $W' EXIT
if [ ! -s "$H/base.tar" ]; then
 mmdebstrap --mode=unshare --arch=arm64 --variant=minbase --format=tar --keyring=/usr/share/keyrings/ubuntu-archive-keyring.gpg \
 --include=g++,libc6-dev,meson,ninja-build,pkgconf,openssl,libgnutls28-dev,libudev-dev,libyaml-dev,libyuv-dev,libjpeg-dev,libdw-dev,python3-jinja2,python3-ply,python3-yaml,libegl-dev,libgles-dev,libgbm-dev,libdrm-dev,libevent-dev \
 resolute $W/base.tar "deb $M resolute main universe" "deb $M resolute-updates main universe" "deb $M resolute-security main universe"
 cp $W/base.tar "$H/base.tar"
fi
tar -C "$H" --exclude=.git --exclude=src/b --owner=0 --group=0 --transform='s,^src,libcamera,' -cf $W/src.tar src
cp "$H/build-in-chroot.sh" $W/b.sh; cp "$H/base.tar" $W/base2.tar; chmod 644 $W/*.tar $W/b.sh
mmdebstrap --unshare-helper sh -ec "mkdir $W/root; tar -C $W/root --exclude='./dev/*' -xf $W/base2.tar; mkdir $W/root/src; tar -C $W/root/src -xf $W/src.tar; cp $W/b.sh $W/root/b.sh; touch $W/root/dev/null; mount --bind /dev/null $W/root/dev/null; mknod $W/root/dev/urandom c 1 9 2>/dev/null || { touch $W/root/dev/urandom; mount --bind /dev/urandom $W/root/dev/urandom; }; mount -t proc proc $W/root/proc || true; chroot $W/root sh /b.sh; cp $W/root/out.tar $W/out.tar; chmod 644 $W/out.tar"
cp $W/out.tar "$H/out.tar"; echo DONE

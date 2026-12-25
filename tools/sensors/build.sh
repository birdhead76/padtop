#!/bin/bash
# base.tar(arm64 빌드 환경)는 처음 한 번만 만든다. 다시 만들려면 지우고 실행.
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); M=http://ports.ubuntu.com/ubuntu-ports; W=$(mktemp -d /var/tmp/ssc.XXXX); chmod 777 $W
trap 'mmdebstrap --unshare-helper rm -rf $W/root || true; rm -rf $W' EXIT
if [ ! -s "$H/base.tar" ]; then
 mmdebstrap --mode=unshare --arch=arm64 --variant=minbase --format=tar --keyring=/usr/share/keyrings/ubuntu-archive-keyring.gpg \
 --include=gcc,libc6-dev,meson,ninja-build,pkgconf,protobuf-compiler,libprotobuf-dev,libjson-c-dev,libglib2.0-dev,libgudev-1.0-dev,libpolkit-gobject-1-dev,libqmi-glib-dev,libprotobuf-c-dev,protobuf-c-compiler,systemd-dev,libudev-dev,udev,systemd \
 resolute $W/base.tar "deb $M resolute main universe" "deb $M resolute-updates main universe" "deb $M resolute-security main universe"
 cp $W/base.tar "$H/base.tar"
fi
tar -C "$H/src" --exclude=.git --exclude=b --owner=0 --group=0 -cf $W/src.tar libssc iio-sensor-proxy hexagonrpc
cp "$H/build-in-chroot.sh" $W/b.sh; cp "$H/base.tar" $W/base2.tar; chmod 644 $W/*.tar $W/b.sh
mmdebstrap --unshare-helper sh -ec "mkdir $W/root; tar -C $W/root --exclude='./dev/*' -xf $W/base2.tar; mkdir $W/root/src; tar -C $W/root/src -xf $W/src.tar; cp $W/b.sh $W/root/b.sh; touch $W/root/dev/null; mount --bind /dev/null $W/root/dev/null; mount -t proc proc $W/root/proc || true; chroot $W/root sh /b.sh; cp $W/root/out.tar $W/out.tar; chmod 644 $W/out.tar"
cp $W/out.tar "$H/out.tar"; echo DONE

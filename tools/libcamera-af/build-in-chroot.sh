#!/bin/sh
# arm64 chroot 안에서 실행: 자동 초점을 넣은 libcamera를 /usr/local용으로 빌드
set -ex
export LC_ALL=C
cd /src/libcamera
meson setup b --prefix=/usr/local --libdir=lib/aarch64-linux-gnu --buildtype=release -Dwerror=false -Dpipelines=simple,uvcvideo -Dipas=simple -Dcam=disabled -Dqcam=disabled -Dgstreamer=disabled -Dv4l2=disabled -Dpycamera=disabled -Ddocumentation=disabled -Dtracing=disabled -Dlc-compliance=disabled -Dtest=false
ninja -C b
DESTDIR=/out ninja -C b install
rm -rf /out/usr/local/include /out/usr/local/lib/aarch64-linux-gnu/pkgconfig
cd /out
find . -type f -o -type l | sort
test -n "$(find . -name 'ipa_soft_simple.so')"
test -n "$(find . -name 'ipa_soft_simple.so.sign')"
tar -C /out --owner=0 --group=0 -cf /out.tar .

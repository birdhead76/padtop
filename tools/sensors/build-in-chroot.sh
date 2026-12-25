#!/bin/sh
# arm64 chroot 안에서 실행: libssc, iio-sensor-proxy, hexagonrpcd를 빌드해 /out 에 설치
# 한 줄에 명령 하나씩 둘 것(&&로 이으면 set -e가 중간 실패를 놓친다)
set -ex
export LC_ALL=C
L=--libdir=lib/aarch64-linux-gnu
rm -rf /out
cd /src/libssc
meson setup b --prefix=/usr $L --buildtype=release
ninja -C b
ninja -C b install
DESTDIR=/out ninja -C b install
ldconfig
cd /src/iio-sensor-proxy
meson setup b --prefix=/usr $L --buildtype=release --sysconfdir=/etc -Dssc-support=enabled -Dgeoclue-user=root
ninja -C b
DESTDIR=/out ninja -C b install
cd /src/hexagonrpc
meson setup b --prefix=/usr $L --buildtype=release
ninja -C b
DESTDIR=/out ninja -C b install
rm -rf /out/usr/include
find /out -name '*.pc' -delete
cd /out
find . -type f | sort
test -n "$(find . -name 'libssc.so*')"
test -n "$(find . -name iio-sensor-proxy -type f)"
find . -name iio-sensor-proxy -type f -exec ldd {} \;
tar -C /out -cf /out.tar .

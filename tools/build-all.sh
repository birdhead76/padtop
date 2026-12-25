#!/bin/bash
# Builds the arm64 programs that go into the image. x86-64 PC with qemu-user, no root needed.
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); cd "$H"; CC=${CROSS_COMPILE:-aarch64-linux-gnu-}gcc
X=$(mktemp -d); trap 'rm -rf "$X"' EXIT
dpkg-deb -x ../kernel/boot/busybox.deb "$X/bb"; install -m755 "$(find "$X/bb" -name busybox -type f)" ../kernel/boot/busybox-arm64

sensors/build.sh
(cd sensors/src/hexagonrpc && $CC -O2 -static -D_GNU_SOURCE -Iinclude -Ihexagonrpcd -Ilibhexagonrpc -o "$H/sensors/hexagonrpcd-static" hexagonrpcd/*.c libhexagonrpc/*.c)
$CC -O2 -Wall -static -o sensors/tabletmode/pad-tablet-mode sensors/tabletmode/pad-tablet-mode.c

libcamera-af/build.sh
tar -C "$X" -xf camera-rotate/dl/pipewire.tar.gz; mkdir "$X/lc"; dpkg-deb -x camera-rotate/dl/libcamera-dev.deb "$X/lc/dev"
tar -C "$X" -xf libcamera-af/out.tar; cp -L "$X"/usr/local/lib/aarch64-linux-gnu/libcamera{,-base}.so.0.7 "$X/lc/"
camera-rotate/build.sh "$X/pipewire-1.6.2" "$X/lc"

dpkg-deb -x vaapi/build/libva-dev.deb "$X/va"
(cd vaapi/src/vaapi-msm/src && $CC -O2 -Wall -Wextra -Wno-unused-parameter -fPIC -fvisibility=hidden -I"$X/va/usr/include" -shared -Wl,-z,defs -o "$H/vaapi/build/msm_drv_video.so" msm_drv_video.c h264.c hevc.c v4l2dec.c -lpthread)

gtk3-longpress/build.sh
E=$H/../rootfs/overlay/usr/local/share/gnome-shell/extensions/hangul-osk@local
glib-compile-resources --sourcedir="$E" --target="$E/osk.gresource" "$E/osk.gresource.xml"
mutter-touchfix/build.sh
echo "tools ready"

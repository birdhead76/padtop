#!/bin/bash
# Collects the parts that are built separately into STAGE. Lenovo firmware and sensor data are NOT in this repository.
# overlay에 없는 것(직접 빌드한 프로그램, 센서 자료, 고친 모듈)을 STAGE에 넣는다:  pad-parts.sh STAGE
# build.sh가 부른다. 원본은 모두 tools/, kernel/, firmware/, rootfs/pad-setup/에 있다.
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); T=$H/../tools; K=$H/../kernel; S=$(realpath "$1")
L=usr/lib/aarch64-linux-gnu
X=$(mktemp -d); trap 'rm -rf "$X"' EXIT
i(){ install -D -m"$1" "$2" "$S/$3"; }

# 센서: 빌드한 프로그램(out.tar), 설정(tools/sensors/etc), 백업에서 꺼낸 자료(firmware/sensors)
mkdir "$X/s"; tar -xf "$T/sensors/out.tar" -C "$X/s"
mkdir -p "$X/s/usr/lib/systemd/system"; mv "$X/s/$L/systemd/system/hexagonrpcd-sdsp.service" "$X/s/usr/lib/systemd/system/"
rm -rf "$X/s/$L/pkgconfig" "$X/s/$L/systemd" "$X/s/usr/share/man"; rm -f "$X/s/$L"/{libssc,libhexagonrpc}.so
cp -a "$X/s/." "$S/"; cp -a "$H/../firmware/sensors/." "$S/"; cp -a "$T/sensors/etc/." "$S/etc/"
i 755 "$T/sensors/hexagonrpcd-static" usr/bin/hexagonrpcd   # 태블릿에서 쓰는 것은 정적 빌드
i 755 "$T/sensors/tabletmode/pad-tablet-mode" usr/libexec/pad-tablet-mode
i 644 "$T/sensors/tabletmode/pad-tablet-mode.service" etc/systemd/system/pad-tablet-mode.service

# 카메라: 고친 libcamera, 화면 회전을 따라가는 PipeWire 플러그인
mkdir "$X/c"; tar -xf "$T/libcamera-af/out.tar" -C "$X/c"
rm -f "$X"/c/usr/local/lib/aarch64-linux-gnu/{libcamera,libcamera-base}.so
cp -a "$X/c/." "$S/"
i 755 "$T/camera-rotate/libspa-libcamera.so" usr/local/lib/aarch64-linux-gnu/spa-0.2/libcamera/libspa-libcamera.so
i 755 "$T/camera-rotate/pad-camera-rotation" usr/local/bin/pad-camera-rotation
i 644 "$T/camera-rotate/pad-camera-rotation.service" etc/systemd/user/pad-camera-rotation.service
i 644 "$T/camera-rotate/50-tb371fc-camera.conf" etc/systemd/user/pipewire.service.d/50-tb371fc-camera.conf

# 영상 칩: VA-API 드라이버
i 644 "$T/vaapi/build/msm_drv_video.so" $L/dri/msm_drv_video.so

# 부팅 때 zram과 블루투스 주소, 스피커 시험
P=$H/pad-setup
i 755 "$P/pad-setup.sh" usr/local/sbin/pad-setup.sh
i 644 "$P/pad-setup.service" etc/systemd/system/pad-setup.service
for f in pad-speakers; do i 755 "$P/$f" usr/local/bin/$f; done
if [ -s "$H/../firmware/bd-address" ]; then i 600 "$H/../firmware/bd-address" etc/pad-bdaddr; fi
i 755 "$T/gtk3-longpress/libpad-longpress.so" usr/local/lib/pad-longpress/libpad-longpress.so
i 644 "$T/ding-touch/ding-long-press.patch" root/ding-long-press.patch

# 터치 버그를 고친 mutter: customize.sh가 설치하고 지운다
for f in "$T"/mutter-touchfix/out/*.deb; do i 644 "$f" "root/mutter-debs/$(basename "$f")"; done

# 새 사용자의 홈: 화면 회전 아이콘, 유튜브 AV1 끄기 확장
i 755 "$P/rotate/pad-rotate" etc/skel/.local/bin/pad-rotate
i 644 "$P/rotate/pad-rotate.desktop" etc/skel/.local/share/applications/pad-rotate.desktop
i 644 "$P/rotate/pad-rotate.svg" etc/skel/.local/share/icons/pad-rotate.svg
for f in manifest.json no-av1.js; do i 644 "$T/youtube-no-av1/$f" etc/skel/youtube-no-av1/$f; done

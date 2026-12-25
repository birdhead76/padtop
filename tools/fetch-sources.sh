#!/bin/bash
# Downloads the pinned sources of everything we changed and applies our patches.
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); cd "$H"
get(){ # sha256 url file
	[ -s "$3" ] || curl -fL --retry 3 -A curl -o "$3" "$2"
	echo "$1  $3" | sha256sum -c
}
src(){ # dir url commit [patch...]
	[ ! -d "$1" ] || return 0
	for n in 1 2 3 4 5; do rm -rf "$1.tmp"; git clone -q "$2" "$1.tmp" && break; echo "retry $n: $2"; sleep 20; done
	git -C "$1.tmp" checkout -q "$3"
	local d=$1; shift 3; for p in "$@"; do git -C "$d.tmp" apply "$H/$p"; done; mv "$d.tmp" "$d"
}
LP=https://launchpad.net/ubuntu/+archive/primary; PORTS=http://ports.ubuntu.com/ubuntu-ports/pool
mkdir -p sensors/src libcamera-af/dl mutter-touchfix/dl camera-rotate/dl vaapi/build
src sensors/src/hexagonrpc https://github.com/linux-msm/hexagonrpc.git 435ed1cd68e20f8a9fe4871233ed1f8ce7ccf9e8 sensors/patches/hexagonrpc-0.5.0-registry-write.patch
src sensors/src/iio-sensor-proxy https://gitlab.freedesktop.org/hadess/iio-sensor-proxy.git 0085ddf8ecb173a1c5fcf2344aa40e561125354f sensors/patches/iio-sensor-proxy-3.9-broadcast.patch
src sensors/src/libssc https://codeberg.org/DylanVanAssche/libssc.git 0cf77b93b55752da34dca2dcecc06fca8665184b sensors/patches/libssc-0.4.4-tb371fc.patch
src vaapi/src https://github.com/denzi2406/tab-s7plus-linux c68dff3b46ed999a56a911f8691c48e872d8e28f vaapi/chrome-early-export-and-hidden-frames.patch
get 32c7a2750c35b551064201e57101f070f3ae082c170a77fffa4ce316343c852f $LP/+files/libva-dev_2.23.0-1ubuntu1.1_arm64.deb vaapi/build/libva-dev.deb
C=$LP/+sourcefiles/libcamera/0.7.0-1ubuntu2
get ebd90a3aa2ca87a39323ffb7a4f5bbf72090b43a2431133759620b63e982db87 $C/libcamera_0.7.0.orig.tar.gz libcamera-af/dl/libcamera_0.7.0.orig.tar.gz
get 0ee3195d74ad85b089c62eb7b2904023f8556544b2d9dbcc67aa834ddde5a09e $C/libcamera_0.7.0-1ubuntu2.debian.tar.xz libcamera-af/dl/libcamera_0.7.0-1ubuntu2.debian.tar.xz
if [ ! -d libcamera-af/src ]; then
	mkdir libcamera-af/src.tmp; tar -C libcamera-af/src.tmp --strip-components=1 -xf libcamera-af/dl/libcamera_0.7.0.orig.tar.gz
	tar -C libcamera-af/src.tmp -xf libcamera-af/dl/libcamera_0.7.0-1ubuntu2.debian.tar.xz
	grep -vE '^(#|$)' libcamera-af/src.tmp/debian/patches/series | while read -r p; do patch -s -d libcamera-af/src.tmp -p1 < "libcamera-af/src.tmp/debian/patches/$p"; done
	patch -s -d libcamera-af/src.tmp -p1 < libcamera-af/libcamera-0.7.0-autofocus.patch; mv libcamera-af/src.tmp libcamera-af/src
fi
M=$LP/+sourcefiles/mutter/50.1-0ubuntu2.6
get f8fb3759c5f1739b5df6e90013f7873dc22639060868cb3a6517e78870cb574c $M/mutter_50.1-0ubuntu2.6.dsc mutter-touchfix/dl/mutter_50.1-0ubuntu2.6.dsc
get 9344502ce473f788795f26b45f8b8ff53c0a36b867470d705a11a3ee0911021e $M/mutter_50.1.orig.tar.xz mutter-touchfix/dl/mutter_50.1.orig.tar.xz
get 12e9a0e691777d84ed13d6c228afb293bf70eef3c658add12f2c4e18a5493d4b $M/mutter_50.1-0ubuntu2.6.debian.tar.xz mutter-touchfix/dl/mutter_50.1-0ubuntu2.6.debian.tar.xz
get 2014c187fccdd6d245585be4eda7dabd781dcddd921604c40ab015bba6cb042d https://gitlab.freedesktop.org/pipewire/pipewire/-/archive/1.6.2/pipewire-1.6.2.tar.gz camera-rotate/dl/pipewire.tar.gz
get 52800f628f664849c1a8e9f59454f69a4a404c20ab7ae000af9f187d0caef364 $LP/+files/libcamera-dev_0.7.0-1ubuntu2_arm64.deb camera-rotate/dl/libcamera-dev.deb
get fcf50794faf920455895d7ef103d1c54b9ebf7f18d2e52982dbf3903b7769592 $LP/+files/busybox-static_1.37.0-7ubuntu1_arm64.deb "$H/../kernel/boot/busybox.deb"
echo "sources ready"

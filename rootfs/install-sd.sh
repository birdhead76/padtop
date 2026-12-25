#!/bin/bash
# ERASES the given USB card reader disk and writes the image, then reads it back.
# SD 카드를 지우고 rootfs 이미지를 쓴다:  sudo rootfs/install-sd.sh /dev/sdX
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); D=${1:?usage: sudo install-sd.sh /dev/sdX}; I=$H/work/tbroot.img
n=${D#/dev/}; s=/sys/block/$n
[ -b "$D" ] && [ -d "$s" ] || { echo "$D: 디스크가 아님"; exit 1; }
[ "$(cat $s/removable)" = 1 ] || { echo "$D: 이동식 장치가 아님"; exit 1; }
[ "$(lsblk -dno TRAN "$D")" = usb ] || { echo "$D: USB 장치가 아님"; exit 1; }
b=$(blockdev --getsize64 "$D"); [ "$b" -gt 14000000000 ] || { echo "$D: 16GB 이상이어야 함($b)"; exit 1; }
! lsblk -no MOUNTPOINT "$D" | grep -q . || { echo "$D: 마운트되어 있음"; exit 1; }
lsblk -o NAME,SIZE,MODEL,LABEL "$D"
read -rp "위 장치를 모두 지웁니다. 계속하려면 $D 입력: " a; [ "$a" = "$D" ] || exit 1
wipefs -aq "$D"
printf 'label: gpt\ntype=0FC63DAF-8483-4772-8E79-3D69D8477DE4, name=tbroot\n' | sfdisk -q "$D"
udevadm settle; P=${D}1; [ -b "$P" ]
dd if="$I" of="$P" bs=4M oflag=direct conv=fsync status=progress
echo "되읽어 비교하는 중"; blockdev --flushbufs "$P"
cmp -n "$(stat -c %s "$I")" "$I" "$P" && echo "SD 쓰기 완료, 검증 일치"

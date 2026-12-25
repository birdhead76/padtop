#!/bin/sh
# 부팅할 때 한 번: zram 스왑과 블루투스 주소. 여러 번 실행해도 된다.
if ! grep -q zram /proc/swaps; then
    modprobe zram
    echo lz4 > /sys/block/zram0/comp_algorithm
    echo 6G > /sys/block/zram0/disksize
    mkswap /dev/zram0 >/dev/null && swapon -p 100 /dev/zram0
fi
sysctl -qw vm.swappiness=150 vm.page-cluster=0
# 부팅 이미지의 DT에 주소가 없어서 직접 넣는다(v2 이미지에서는 필요 없음)
if [ -r /etc/pad-bdaddr ]; then
    i=0
    while [ $i -lt 20 ] && [ ! -e /sys/class/bluetooth/hci0 ]; do sleep 1; i=$((i + 1)); done
    if ! timeout 5 bluetoothctl list | grep -qi "$(cat /etc/pad-bdaddr)"; then
        timeout 8 script -qec "btmgmt --index 0 public-addr $(cat /etc/pad-bdaddr)" /dev/null </dev/null >/dev/null
        sleep 4
    fi
    timeout 8 bluetoothctl power on >/dev/null
fi
exit 0

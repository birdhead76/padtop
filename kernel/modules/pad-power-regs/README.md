# pad_power_regs

`충전 상태` 앱(`rootfs/overlay/usr/local/bin/pad-charge`)의 **실시간 값** 탭이 읽는 파일을 만든다.
`/sys/kernel/pad_power/{pm8150b,pm8150b_gpio,smb1396}`, 한 줄에 `주소 값`(16진수). 읽기만 하고, 주소 목록은 고정되어 있다.
debugfs는 읽다가 기기가 멈춘 적이 있어 쓰지 않는다. 부팅 때 `/etc/modules-load.d/pad-power-regs.conf`로 올라간다.

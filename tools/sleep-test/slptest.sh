#!/bin/bash
# 사용: slptest.sh <초>  (시험용: 알람을 맞추고 s2idle로 들어갔다 나온다)
N=$1; L=/var/log/pad-sleep-test.log
st(){ echo "$1 $(date '+%T') up=$(cut -d' ' -f1 /proc/uptime) mono/boot rtc=$(cat /sys/class/rtc/rtc0/since_epoch) charge=$(cat /sys/class/power_supply/mm8013/charge_now 2>/dev/null) cur=$(cat /sys/class/power_supply/mm8013/current_now) temp=$(cat /sys/class/thermal/thermal_zone*/temp 2>/dev/null | sort -n | tail -1)"; grep . /sys/devices/system/cpu/cpu0/cpuidle/state*/s2idle/{usage,time} 2>/dev/null; }
exec >>$L 2>&1
echo "##### $(date) N=$N boot=$(cat /proc/sys/kernel/random/boot_id)"
A=/sys/class/rtc/rtc0/wakealarm
if [ "$2" = alarm ]; then rtcwake -m on -s $N; echo "alarm rc=$?"; exit; fi
echo 0 > $A; echo "+$N" > $A || { echo "알람 실패"; exit 1; }
st before; sync
echo freeze > /sys/power/state; echo "suspend rc=$?"
st after; grep . /sys/power/suspend_stats/* | grep -v ':0$'; echo "wakeup_irq $(cat /sys/power/pm_wakeup_irq 2>&1)"
echo 0 > $A; sync

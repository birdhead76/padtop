#!/bin/bash
# 패드에서 실행: 보이지 않는 별도 GNOME 화면에서 Nemo를 터치로 시험한다. 사용자의 화면은 건드리지 않는다.
T=/dev/shm/nest; M=$1; rm -rf $T; mkdir -p $T/{c,k,s,r,d,shot,files}; chmod 700 $T/r
for i in $(seq -w 1 80); do echo $i > $T/files/file$i.txt; done
cat > $T/in.sh <<'E'
g(){ gsettings set "$@"; }
g org.gnome.shell welcome-dialog-last-shown-version 99; g org.gnome.desktop.interface enable-animations false; g org.nemo.window-state geometry '1000x700+50+50'
nice -n 10 timeout -k 2 100 gnome-shell --headless --no-x11 --unsafe-mode --virtual-monitor 1472x920 --wayland-display nest-0 > $T/log 2>&1 &
ev(){ timeout 8 gdbus call --timeout 7 --session -d org.gnome.Shell -o /org/gnome/Shell -m org.gnome.Shell.Eval "$1" 2>&1 | cut -c1-600; }
for i in $(seq 1 14); do sleep 3; case "$(ev '1+1')" in *true*) echo "ready $((i*3))s"; break;; esac; done
ev "Main.overview.hide(); global.T=imports.gi.Clutter.get_default_backend().get_default_seat().create_virtual_device(imports.gi.Clutter.InputDeviceType.TOUCHSCREEN_DEVICE); 'ok'"
now="imports.gi.GLib.get_monotonic_time()"
down(){ ev "global.T.notify_touch_down($now,0,$1,$2)" >/dev/null; }; move(){ ev "global.T.notify_touch_motion($now,0,$1,$2)" >/dev/null; }; up(){ ev "global.T.notify_touch_up($now,0)" >/dev/null; }
shot(){ gdbus call --session -d org.gnome.Shell.Screenshot -o /org/gnome/Shell/Screenshot -m org.gnome.Shell.Screenshot.Screenshot false false $T/shot/$1.png >/dev/null 2>&1 || echo "shot fail"; }
for mode in $MODES; do
 [ $mode = off ] && export PAD_LONGPRESS_OFF=1 || unset PAD_LONGPRESS_OFF
 LD_PRELOAD=$M GTK_MODULES=$M PAD_LONGPRESS_DEBUG=1 GDK_BACKEND=wayland WAYLAND_DISPLAY=nest-0 nemo $T/files > $T/nemo-$mode.log 2>&1 & N=$!
 sleep 8; ev "(()=>{const w=global.get_window_actors().map(a=>a.meta_window).filter(w=>w.get_wm_class()); const r=w[0].get_frame_rect(); global.R=r; return w.length+' '+w[0].get_wm_class()+' '+[r.x,r.y,r.width,r.height].join(',')})()"
 X=$(ev "global.R.x+Math.round(global.R.width*0.45)" | grep -oE '[0-9]+' | tail -1); Y=$(ev "global.R.y+Math.round(global.R.height*0.5)" | grep -oE '[0-9]+' | tail -1); echo "at $X $Y"
 IX=$((X+78)); IY=$((Y+64))
 down $IX $IY; sleep 1; shot $mode-1hold; up; sleep 0.7; shot $mode-2lift
 down $((X-250)) $((Y+330)); up; sleep 0.7; shot $mode-3closed
 down $X $Y; sleep 1; up; sleep 0.5; shot $mode-4blank
 down $((X-250)) $((Y+330)); up; sleep 0.7
 down $X $((Y+100)); for d in 20 40 60 80 100 120 140 160 180 200; do move $X $((Y+100-d)); done; shot $mode-5drag; up; sleep 1.5; shot $mode-6after
 down $IX $IY; up; sleep 1; shot $mode-7tap
 ev "global.D=(x,y)=>{const t=$now;global.T.notify_touch_down(t,0,x,y);global.T.notify_touch_up(t+40000,0);global.T.notify_touch_down(t+160000,0,x,y);global.T.notify_touch_up(t+200000,0);return 1}" >/dev/null
 ev "global.D($IX,$IY)" >/dev/null; sleep 4; shot $mode-8double
 kill $N; sleep 1
done
kill %1; sleep 1; kill -9 %1 2>/dev/null
E
export T M MODES="${2:-off on}"
env -u DISPLAY -u WAYLAND_DISPLAY -u DBUS_SESSION_BUS_ADDRESS XDG_CONFIG_HOME=$T/c XDG_DATA_HOME=$T/d XDG_STATE_HOME=$T/s XDG_CACHE_HOME=$T/k XDG_RUNTIME_DIR=$T/r GSETTINGS_BACKEND=keyfile dbus-run-session -- bash $T/in.sh 2>&1 | grep -vE 'dbus-daemon|portal|^$'
for f in $T/nemo-*.log; do echo "== $f"; grep -E 'pad-longpress|CRITICAL|Failed to load' $f | sort | uniq -c | head -12; done
m(){ for p in $(pgrep -u pad); do { tr '\0' '\n' < /proc/$p/environ | grep -qx "XDG_RUNTIME_DIR=$T/r" && echo $p; } 2>/dev/null; done; }
K=$(m); [ -n "$K" ] && kill $K 2>/dev/null; sleep 1; K=$(m); [ -n "$K" ] && kill -9 $K 2>/dev/null; echo "left: $(m | wc -l)"; ls $T/shot

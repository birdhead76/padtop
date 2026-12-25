#!/bin/bash
# 패드에서 실행: 보이지 않는 별도 GNOME 화면에서 Nemo를 터치로 시험한다. 사용자의 화면은 건드리지 않는다.
T=/dev/shm/nest; M=$1; rm -rf $T; mkdir -p $T/{c,k,s,r,d,shot,files} $T/d/gnome-shell/extensions; mkdir -p $T/c/gtk-4.0; [ -n "$CSS" ] && cp /dev/shm/g4touch.css $T/c/gtk-4.0/gtk.css; tar xf /dev/shm/dingb.tar -C $T/d/gnome-shell/extensions; chmod 700 $T/r
for i in $(seq -w 1 80); do echo $i > $T/files/file$i.txt; done
cat > $T/in.sh <<'E'
g(){ gsettings set "$@"; }
g org.gnome.shell welcome-dialog-last-shown-version 99; g org.gnome.desktop.interface enable-animations false; g org.nemo.window-state geometry '1000x700+50+50'
g org.gnome.shell enabled-extensions "['ding@rastersoft.com']"; nice -n 10 timeout -k 2 100 gnome-shell --headless --no-x11 --unsafe-mode --virtual-monitor 1472x920 --wayland-display nest-0 > $T/log 2>&1 &
ev(){ timeout 8 gdbus call --timeout 7 --session -d org.gnome.Shell -o /org/gnome/Shell -m org.gnome.Shell.Eval "$1" 2>&1 | cut -c1-600; }
for i in $(seq 1 14); do sleep 3; case "$(ev '1+1')" in *true*) echo "ready $((i*3))s"; break;; esac; done
ev "Main.overview.hide(); global.T=imports.gi.Clutter.get_default_backend().get_default_seat().create_virtual_device(imports.gi.Clutter.InputDeviceType.TOUCHSCREEN_DEVICE); 'ok'"
now="imports.gi.GLib.get_monotonic_time()"
down(){ ev "global.T.notify_touch_down($now,0,$1,$2)" >/dev/null; }; move(){ ev "global.T.notify_touch_motion($now,0,$1,$2)" >/dev/null; }; up(){ ev "global.T.notify_touch_up($now,0)" >/dev/null; }
shot(){ gdbus call --session -d org.gnome.Shell.Screenshot -o /org/gnome/Shell/Screenshot -m org.gnome.Shell.Screenshot.Screenshot false false $T/shot/$1.png >/dev/null 2>&1 || echo "shot fail"; }

mkdir -p $T/c/gtk-4.0; [ -n "$CSS" ] && cp /dev/shm/g4touch.css $T/c/gtk-4.0/gtk.css
WR='(()=>{const w=global.get_window_actors().map(a=>a.meta_window).filter(w=>w.get_wm_class()&&/auti/.test(w.get_wm_class())); const r=w[0].get_frame_rect(); global.R=r; return [r.x,r.y,r.width,r.height].join()})()'
sleep 3; shot d0; down 1410 850; sleep 1; shot d1hold; up; sleep 0.6; shot d2lift; sleep 1; shot d2b
down 1000 600; up; sleep 0.8; shot d3closed; down 66 208; sleep 1; up; sleep 0.8; shot t1trash; down 1000 600; up; sleep 0.8; shot t2closed; down 700 500; sleep 1; up; sleep 0.6; shot d4blank; down 1200 300; up; sleep 1
GDK_BACKEND=wayland WAYLAND_DISPLAY=nest-0 dbus-run-session -- nautilus --new-window $T/files > $T/naut.log 2>&1 & N=$!
sleep 9; ev "$WR"
X=$(ev "global.R.x+90" | grep -oE '[0-9]+' | tail -1); Y=$(ev "global.R.y+80" | grep -oE '[0-9]+' | tail -1); echo at $X $Y
down $X $((Y+42)); sleep 0.1; up; sleep 1.5; down $X $((Y+84)); sleep 0.1; up; sleep 1.5; shot n2; down $X $Y; up; sleep 1; 
kill $N; sleep 1; GDK_BACKEND=wayland WAYLAND_DISPLAY=nest-0 dbus-run-session -- nautilus --new-window $T/files > $T/naut.log 2>&1 & N=$!; sleep 5; ev "$WR"
FX=$(ev "global.R.x+290" | grep -oE '[0-9]+' | tail -1); FY=$(ev "global.R.y+120" | grep -oE '[0-9]+' | tail -1)
down $FX $FY; sleep 1.2; shot n5hold; up; sleep 0.6; shot n6lift
kill $N; sleep 1
kill %1; sleep 1; kill -9 %1 2>/dev/null
E
export T M MODES="${2:-off on}"
env -u DISPLAY -u WAYLAND_DISPLAY -u DBUS_SESSION_BUS_ADDRESS XDG_CONFIG_HOME=$T/c XDG_DATA_HOME=$T/d XDG_STATE_HOME=$T/s XDG_CACHE_HOME=$T/k XDG_RUNTIME_DIR=$T/r GSETTINGS_BACKEND=keyfile XDG_CURRENT_DESKTOP=ubuntu:GNOME dbus-run-session -- bash $T/in.sh 2>&1 | grep -vE 'dbus-daemon|portal|^$'
grep -iE 'ding|JS ERROR|TypeError' $T/log | head -12; for f in $T/nemo-*.log; do false && echo "== $f"; grep -E 'pad-longpress|CRITICAL|Failed to load' $f | sort | uniq -c | head -12; done
m(){ for p in $(pgrep -u pad); do { tr '\0' '\n' < /proc/$p/environ | grep -qx "XDG_RUNTIME_DIR=$T/r" && echo $p; } 2>/dev/null; done; }
K=$(m); [ -n "$K" ] && kill $K 2>/dev/null; sleep 1; K=$(m); [ -n "$K" ] && kill -9 $K 2>/dev/null; echo "left: $(m | wc -l)"; ls $T/shot

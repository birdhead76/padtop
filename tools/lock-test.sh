#!/bin/bash
# 패드에서 실행: 보이지 않는 GNOME 화면에서 pad-lock 확장과 tb-powerkey의 1분 절전을 시험한다(절전은 기록만)
T=/dev/shm/lk; rm -rf $T; mkdir -p $T/{c,k,s,r,d/gnome-shell/extensions}; chmod 700 $T/r; tar xf /dev/shm/padlock.tar -C $T/d/gnome-shell/extensions; mkfifo $T/key; export T
cat > $T/in.sh <<'E'
gsettings set org.gnome.shell welcome-dialog-last-shown-version 99; [ "$1" = on ] && gsettings set org.gnome.shell enabled-extensions "['pad-lock@local']"
MUTTER_DEBUG_RESET_IDLETIME=1 nice timeout -k 2 60 gnome-shell --unsafe-mode --headless --no-x11 --virtual-monitor 1280x800 --wayland-display lk-0 > $T/log 2>&1 &
for i in $(seq 20); do sleep 1.5; gdbus call --session -d org.gnome.ScreenSaver -o /org/gnome/ScreenSaver -m org.gnome.ScreenSaver.GetActive >/dev/null 2>&1 && break; done; sleep 3
gdbus monitor --session -d org.gnome.ScreenSaver > $T/mon & sleep 1
exec 9<>$T/key; PYTHONUNBUFFERED=1 PAD_POWERKEY_DRY=1 PAD_LOCK_IDLE_MS=5000 PAD_CHARGER_ONLINE=$T/online PAD_POWERKEY_DEV=$T/key python3 /dev/shm/tb-powerkey > $T/pk 2>&1 &
echo 0 > $T/online; sleep 7; echo "unlocked idle: [$(cat $T/pk)]"
gdbus call --session -d org.gnome.Mutter.IdleMonitor -o /org/gnome/Mutter/IdleMonitor/Core -m org.gnome.Mutter.IdleMonitor.ResetIdletime
gdbus call --session -d org.gnome.ScreenSaver -o /org/gnome/ScreenSaver -m org.gnome.ScreenSaver.SetActive true; sleep 3
echo "active: $(gdbus call --session -d org.gnome.ScreenSaver -o /org/gnome/ScreenSaver -m org.gnome.ScreenSaver.GetActive)  at 3s: [$(cat $T/pk)]"; echo "painted black: $(gdbus call --session -d org.gnome.Shell -o /org/gnome/Shell -m org.gnome.Shell.Eval 'const s=Main.screenShield; `short ${s._shortLightbox.visible} long ${s._longLightbox.visible} locked ${s.locked} mode ${Main.sessionMode.currentMode}`')"; sleep 4; echo "after idle: [$(cat $T/pk)]"
gdbus call --session -d org.gnome.ScreenSaver -o /org/gnome/ScreenSaver -m org.gnome.ScreenSaver.SetActive false; sleep 1.5; echo "signals:"; grep Changed $T/mon
kill $(jobs -p); sleep 2; kill -9 $(jobs -p) 2>/dev/null
E
env -u DISPLAY -u WAYLAND_DISPLAY -u DBUS_SESSION_BUS_ADDRESS XDG_CONFIG_HOME=$T/c XDG_DATA_HOME=$T/d XDG_STATE_HOME=$T/s XDG_CACHE_HOME=$T/k XDG_RUNTIME_DIR=$T/r GSETTINGS_BACKEND=keyfile dbus-run-session -- bash $T/in.sh $1 2>&1 | grep -vE 'dbus-daemon|portal|^$|^\(\)$'
grep -E 'pad-lock|JS ERROR' $T/log | head -5; rm -rf $T

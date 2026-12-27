import Clutter from 'gi://Clutter';
import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import St from 'gi://St';

import {Extension} from 'resource:///org/gnome/shell/extensions/extension.js';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import * as Volume from 'resource:///org/gnome/shell/ui/status/volume.js';

// 창마다 누를 키(evdev). 터미널의 클로드는 스페이스, 클로드 앱은 받아쓰기 단축키 Ctrl+D
const SPACE = [57], CTRL_D = [29, 32], ENTER = [28];
const SETTLE = 1500; // 앱이 마이크를 놓은 뒤 마지막 글자가 들어올 때까지 기다리는 시간(ms)
const APPS = [['com.anthropic.claude', CTRL_D], ...['ptyxis', 'terminal', 'kgx', 'console', 'konsole', 'xterm'].map(t => [t, SPACE])];

function focusKeys() {
    const cls = (global.display.focus_window?.get_wm_class() ?? '').toLowerCase();
    return APPS.find(([name]) => cls.includes(name))?.[1] ?? null;
}
const BIG = 72, GAP = 16;
const APP = 'voice-button.desktop'; // 하단바에 들어가 있을 때의 아이콘
const IFACE = '<node><interface name="local.VoiceButton"><method name="Show"/></interface></node>';
const DRAG = 16;       // 이만큼 움직이면 끌기로 본다
const LONG_PRESS = 600; // ms

const clamp = v => Math.min(Math.max(v, 0), 1);
const smooth = v => v * v * (3 - 2 * v);

const STRIPS = 36;
const COLOR = 'rgba(53,132,228,0.75)', SOLID = 'rgb(48,122,216)';

// 맥의 지니 효과. 버튼을 얇은 가로 띠로 나누어 곡선을 따라 흘려보낸다.
// 아래쪽 띠가 먼저 늘어나 하단바로 빨려 들어가고 위쪽이 뒤따라간다. 0 = 원래 모양, 1 = 하단바 안
const buttonStyle = c => `background-color: ${c}; border-radius: ${BIG / 2}px; color: white;`;

// 클로드 앱이 마이크를 쓰는 중인가(받아쓰기 중)
const appRecording = () => Volume.getMixerControl().get_source_outputs()
    .some(s => (s.get_name() ?? '').toLowerCase() === 'claude');

class Genie {
    constructor(button, dx, dy) {
        this._path = [[0, 0], [dx * 0.2, dy * 0.25 - Math.abs(dx) * 0.2], [dx, dy - Math.max(200, dy * 0.6)], [dx, dy]];
        // 출발할 때의 진행 방향. 버튼이 먼저 이쪽으로 돌아선 뒤 늘어난다
        const [, first] = this._path;
        this._turn = Math.atan2(first[1], first[0]) - Math.PI / 2;
        if (this._turn < -Math.PI)
            this._turn += 2 * Math.PI;
        this.actor = new Clutter.Actor({x: button.x, y: button.y, width: BIG, height: BIG, reactive: false});
        this._h = BIG / STRIPS;
        this._strips = [];
        for (let i = 0; i < STRIPS; i++) {
            // 바깥은 회전, 안쪽은 늘이기. 한 액터에 함께 주면 늘어나는 방향이 틀어진다
            const strip = new Clutter.Actor({width: BIG, height: this._h});
            strip.set_pivot_point(0.5, 0.5);
            const slice = new Clutter.Actor({width: BIG, height: this._h, clip_to_allocation: true});
            slice.set_pivot_point(0.5, 0.5);
            strip.add_child(slice);
            slice.add_child(new Clutter.Clone({source: button, width: BIG, height: BIG, y: -i * this._h}));
            strip.set_position(0, i * this._h);
            this.actor.add_child(strip);
            this._strips.push(strip);
        }
    }

    _center(ty, t) {
        const s = clamp(clamp((t - 0.08) / 0.92) * 1.45 - (1 - ty) * 0.45) ** 1.7;
        const turn = this._turn * smooth(clamp(t / 0.24));
        const [a, b, c, d] = this._path, r = 1 - s;
        const at = i => r * r * r * a[i] + 3 * r * r * s * b[i] + 3 * r * s * s * c[i] + s * s * s * d[i];
        const rest = (ty - 0.5) * BIG * (1 - s); // 원래 높이만큼의 간격은 가면서 없어진다
        return [at(0) - Math.sin(turn) * rest, at(1) + Math.cos(turn) * rest, s];
    }

    set progress(t) {
        this._strips.forEach((strip, i) => {
            const [ax, ay] = this._center(i / STRIPS, t);
            const [bx, by, s] = this._center((i + 1) / STRIPS, t);
            const len = Math.hypot(bx - ax, by - ay);
            const angle = len > 0.01 ? Math.atan2(by - ay, bx - ax) * 180 / Math.PI - 90 : 0;
            strip.translation_x = (ax + bx) / 2;
            strip.translation_y = (ay + by) / 2 - (i + 0.5) * this._h + BIG / 2;
            strip.rotation_angle_z = angle;
            const slice = strip.first_child;
            slice.scale_x = 1 - 0.84 * smooth(s);
            slice.scale_y = t <= 0 ? 1 : (len + 1) / this._h; // 이음새가 보이지 않게 조금 겹친다
            strip.visible = t <= 0 || s < 1;
        });
    }
}

// 터치: 스페이스 입력 / 끌기: 이동 / 길게 누르기: 하단바로 들어가기(하단바의 마이크 아이콘을 누르면 다시 나옴)
export default class VoiceButton extends Extension {
    enable() {
        const seat = global.stage.context.get_backend().get_default_seat();
        this._keyboard = seat.create_virtual_device(Clutter.InputDeviceType.KEYBOARD_DEVICE);
        this._file = Gio.File.new_for_path(GLib.build_filenamev([GLib.get_user_config_dir(), 'voice-button.json']));
        // x, y: 화면에서의 비율(버튼 가운데). 없으면 왼쪽 아래 기본 위치
        this._state = {x: null, y: null, docked: false};
        try {
            Object.assign(this._state, JSON.parse(new TextDecoder().decode(this._file.load_contents(null)[1])));
        } catch { /* 처음 실행 */ }

        this._icon = new St.Icon({icon_name: 'audio-input-microphone-symbolic', x_expand: true, y_expand: true,
            icon_size: 36, x_align: Clutter.ActorAlign.CENTER, y_align: Clutter.ActorAlign.CENTER});
        this._button = new St.Bin({child: this._icon, reactive: true, can_focus: false, visible: false,
            style: buttonStyle(COLOR)});
        this._button.set_size(BIG, BIG);
        this._button.set_pivot_point(0.5, 0.5);
        this._button.connect('destroy', () => (this._button = null));
        this._button.connect('touch-event', (_a, e) => this._onEvent(e));
        this._button.connect('button-press-event', (_a, e) => this._onEvent(e));
        this._button.connect('motion-event', (_a, e) => this._onEvent(e));
        this._button.connect('button-release-event', (_a, e) => this._onEvent(e));
        Main.layoutManager.addTopChrome(this._button);

        global.display.connectObject('notify::focus-window', () => this._update(), this);
        Main.layoutManager.connectObject('monitors-changed', () => this._update(), this);
        Main.keyboard.connectObject('visibility-changed', () => this._update(), this);
        Main.layoutManager.keyboardBox.connectObject('notify::height', () => this._update(), this);
        this._dbus = Gio.DBusExportedObject.wrapJSObject(IFACE, this);
        this._dbus.export(Gio.DBus.session, '/local/VoiceButton');
        this._pin(this._state.docked);
        this._update();
    }

    _update() {
        if (!this._button || this._press?.dragging || this._animating)
            return;
        this._button.visible = !this._state.docked && focusKeys() !== null;

        const m = Main.layoutManager.primaryMonitor;
        if (!m)
            return;
        let cx = this._state.x === null ? GAP + BIG / 2 : this._state.x * m.width;
        let cy = this._state.y === null ? m.height - 130 - BIG / 2 : this._state.y * m.height;
        // 화면 밖으로 나가지 않게, 화면 키보드가 떠 있으면 그 위로
        const bottom = m.height - (Main.keyboard.visible ? Main.layoutManager.keyboardBox.height + GAP : 0);
        cx = Math.min(Math.max(cx, BIG / 2), m.width - BIG / 2);
        cy = Math.min(Math.max(cy, BIG / 2 + 40), bottom - BIG / 2);
        this._button.set_position(Math.round(m.x + cx - BIG / 2), Math.round(m.y + cy - BIG / 2));
    }

    _onEvent(event) {
        const T = Clutter.EventType;
        const [x, y] = event.get_coords();
        switch (event.type()) {
        case T.TOUCH_BEGIN:
        case T.BUTTON_PRESS:
            if (this._press || this._animating)
                return Clutter.EVENT_STOP;
            this._press = {x, y, bx: this._button.x, by: this._button.y, dragging: false};
            this._button.opacity = 160;
            this._timer = GLib.timeout_add(GLib.PRIORITY_DEFAULT, LONG_PRESS, () => {
                this._timer = 0;
                if (this._press && !this._press.dragging) {
                    this._press = null; // 손을 떼는 신호는 무시한다
                    this._dock();
                }
                return GLib.SOURCE_REMOVE;
            });
            return Clutter.EVENT_STOP;
        case T.TOUCH_UPDATE:
        case T.MOTION: {
            const p = this._press;
            if (!p)
                return Clutter.EVENT_PROPAGATE;
            if (!p.dragging && Math.hypot(x - p.x, y - p.y) > DRAG) {
                p.dragging = true;
                this._clearTimer();
            }
            if (p.dragging)
                this._button.set_position(Math.round(p.bx + x - p.x), Math.round(p.by + y - p.y));
            return Clutter.EVENT_STOP;
        }
        case T.TOUCH_END:
        case T.TOUCH_CANCEL:
        case T.BUTTON_RELEASE: {
            const p = this._press;
            this._press = null;
            this._clearTimer();
            if (!p)
                return Clutter.EVENT_STOP;
            this._button.opacity = 255;
            if (p.dragging) {
                const m = Main.layoutManager.primaryMonitor;
                this._state.x = (this._button.x + this._button.width / 2 - m.x) / m.width;
                this._state.y = (this._button.y + this._button.height / 2 - m.y) / m.height;
                this._save();
                this._update();
            } else if (event.type() !== T.TOUCH_CANCEL) {
                this._tap();
            }
            return Clutter.EVENT_STOP;
        }
        }
        return Clutter.EVENT_PROPAGATE;
    }

    // 지니 효과를 한 번 재생한다. toDock: 들어가기 / 아니면 나오기
    _play(toDock, done) {
        const m = Main.layoutManager.primaryMonitor;
        if (!m || !St.Settings.get().enable_animations) {
            done();
            return;
        }
        this._animating = true;
        this._button.opacity = 255;
        this._button.style = buttonStyle(SOLID); // 띠가 겹쳐도 줄무늬가 안 보이게 불투명하게
        const genie = new Genie(this._button, m.x + m.width / 2 - this._button.x - BIG / 2, m.y + m.height - this._button.y - BIG / 4);
        genie.progress = toDock ? 0 : 1;
        Main.uiGroup.add_child(genie.actor);
        this._button.opacity = 0;
        this._timeline = new Clutter.Timeline({actor: genie.actor, duration: toDock ? 720 : 620});
        const step = () => {
            const p = this._timeline.get_progress();
            genie.progress = toDock ? p : 1 - p;
        };
        this._timeline.connect('new-frame', step);
        this._timeline.connect('stopped', () => {
            this._timeline = null;
            this._animating = false;
            if (this._button) {
                this._button.style = buttonStyle(COLOR);
                this._button.opacity = 255;
                done();
            }
            genie.actor.destroy();
        });
        this._timeline.start();
    }

    _dock() {
        this._play(true, () => {
            this._button.hide();
            this._state.docked = true;
            this._save();
            this._pin(true);
            this._update();
        });
    }

    // D-Bus: 하단바의 마이크 아이콘을 누르면 불린다
    Show() {
        if (!this._state.docked || this._animating)
            return;
        this._state.docked = false;
        this._save();
        this._update();
        const done = () => {
            this._pin(false);
            this._update();
        };
        if (this._button.visible)
            this._play(false, done);
        else
            done();
    }

    _pin(on) {
        const ids = global.settings.get_strv('favorite-apps');
        if (ids.includes(APP) !== on)
            global.settings.set_strv('favorite-apps', on ? [...ids, APP] : ids.filter(i => i !== APP));
    }

    _save() {
        try {
            this._file.replace_contents(JSON.stringify(this._state), null, false, Gio.FileCreateFlags.NONE, null);
        } catch (e) {
            console.error('voice-button: ' + e);
        }
    }

    _clearTimer() {
        if (this._timer)
            GLib.source_remove(this._timer);
        this._timer = 0;
    }

    _tap() {
        const keys = focusKeys();
        if (!keys)
            return;
        this._cancelSend();
        const stopping = keys === CTRL_D && appRecording();
        this._type(keys);
        if (stopping)
            this._sendWhenDone();
    }

    _type(keys) {
        let now = GLib.get_monotonic_time();
        for (const k of keys)
            this._keyboard.notify_key(now += 1000, k, Clutter.KeyState.PRESSED);
        for (const k of [...keys].reverse())
            this._keyboard.notify_key(now += 1000, k, Clutter.KeyState.RELEASED);
    }

    // 앱에서 받아쓰기를 끄면, 글자가 다 들어온 뒤 Enter를 눌러 바로 보낸다.
    // 그 사이 다른 창으로 옮기거나 버튼을 다시 누르면 보내지 않는다
    _sendWhenDone() {
        const win = global.display.focus_window;
        let waited = 0, closed = 0;
        this._send = GLib.timeout_add(GLib.PRIORITY_DEFAULT, 100, () => {
            waited += 100;
            closed = appRecording() ? 0 : closed + 100;
            if (global.display.focus_window === win && closed < SETTLE && waited < 8000)
                return GLib.SOURCE_CONTINUE;
            this._send = 0;
            if (global.display.focus_window === win && closed >= SETTLE)
                this._type(ENTER);
            return GLib.SOURCE_REMOVE;
        });
    }

    _cancelSend() {
        if (this._send)
            GLib.source_remove(this._send);
        this._send = 0;
    }

    disable() {
        this._clearTimer();
        this._cancelSend();
        this._press = null;
        this._timeline?.stop();
        this._animating = false;
        this._dbus?.unexport();
        this._dbus = null;
        global.display.disconnectObject(this);
        Main.layoutManager.disconnectObject(this);
        Main.keyboard.disconnectObject(this);
        Main.layoutManager.keyboardBox.disconnectObject(this);
        this._button?.destroy();
        this._button = null;
        this._icon = null;
        this._keyboard = null;
    }
}

// SPDX-FileCopyrightText: 2026 birdhead76
// SPDX-License-Identifier: GPL-2.0-or-later
import Gio from 'gi://Gio';
import GLib from 'gi://GLib';
import GObject from 'gi://GObject';
import {Extension, InjectionManager} from 'resource:///org/gnome/shell/extensions/extension.js';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import {QuickToggle, SystemIndicator} from 'resource:///org/gnome/shell/ui/quickSettings.js';
import {Follower, MIN, relaxBias, target} from './curve.js';

const NAME = 'net.hadess.SensorProxy';
const PATH = '/net/hadess/SensorProxy';
const STEP_MS = 50;

// 빠른 설정의 버튼. 끄면 막대로 맞춘 밝기에 고정된다.
const AutoToggle = GObject.registerClass(
class AutoToggle extends QuickToggle {
    _init(settings) {
        const korean = GLib.get_language_names()[0].startsWith('ko');
        super._init({
            title: korean ? '자동 밝기' : 'Auto Brightness',
            iconName: 'display-brightness-symbolic',
            toggleMode: true,
        });
        settings.bind('ambient-enabled', this, 'checked', Gio.SettingsBindFlags.DEFAULT);
    }
});

// 자동 밝기 스위치(ambient-enabled)가 켜져 있을 때만, 백라이트에 쓰는 값을 바꿔 준다.
// 막대는 실제 밝기를 따라 움직이고, 사용자가 옮기면 그만큼을 배율(_bias)로 기억한다.
export default class PadBrightness extends Extension {
    enable() {
        this._manager = Main.brightnessManager;
        this._follower = new Follower();
        this._lux = null;
        this._injections = new InjectionManager();
        this._file = GLib.build_filenamev([GLib.get_user_state_dir(), 'pad-brightness']);
        this._bias = this._loadBias();
        this._cancellable = new Gio.Cancellable();
        this._settings = new Gio.Settings({schema_id: 'org.gnome.settings-daemon.plugins.power'});
        this._settings.connectObject('changed::ambient-enabled', () => this._switched(), this);
        this._indicator = new SystemIndicator();
        this._indicator.quickSettingsItems.push(new AutoToggle(this._settings));
        Main.panel.statusArea.quickSettings.addExternalIndicator(this._indicator);
        this._manager.connectObject(
            'changed', () => this._hook(),
            'user-update', () => this._userUpdate(), this);
        this._hook();
        this._watch = Gio.bus_watch_name(Gio.BusType.SYSTEM, NAME, Gio.BusNameWatcherFlags.NONE,
            () => this._appeared(), () => this._vanished());
    }

    disable() {
        Gio.bus_unwatch_name(this._watch);
        this._cancellable.cancel();
        this._claim(false);
        this._vanished();
        this._stopTimer();
        if (this._saveTimer)
            this._saveBias();
        this._indicator.quickSettingsItems.forEach(item => item.destroy());
        this._indicator.destroy();
        this._indicator = null;
        this._settings.disconnectObject(this);
        this._manager.disconnectObject(this);
        this._injections.clear();
        this._hooked = null;
        this._lux = null;
        this._manager._sync({showOSD: false});
        this._injections = this._settings = this._manager = this._follower = this._cancellable = null;
    }

    get _auto() {
        return this._lux !== null && this._follower.level !== null &&
            this._settings.get_boolean('ambient-enabled');
    }

    _hook() {
        const [scale] = this._manager.scales;
        const proto = scale ? Object.getPrototypeOf(scale) : null;
        if (!proto || this._hooked === proto)
            return;
        this._hooked = proto;
        const self = this;
        this._injections.overrideMethod(proto, 'setBacklight', original => function (brightness) {
            // GNOME의 계산(조도 비례 + 막대 - 0.5) 대신 언제나 막대 값을 그대로 쓴다
            const limit = self._manager.dimming ? self._manager._dimmingTarget : 1;
            brightness = Math.min(limit, self._auto ? Math.max(MIN, this.value) : this.value);
            original.call(this, brightness);
        });
        // 재부팅, 화면 회전 때 GNOME은 막대를 지금 백라이트 값으로 덮어쓴다.
        // 화면이 어둡게 된 순간의 값일 수도 있으므로 계산한 목표로 되돌린다.
        this._injections.overrideMethod(proto, 'syncWithBacklight', original => function () {
            const changed = original.call(this);
            if (changed && self._auto)
                this.value = self._target;
            return changed;
        });
        this._setSlider();
        this._manager._sync({showOSD: false});
    }

    get _target() {
        return target(this._follower.level, this._bias);
    }

    _setSlider() {
        if (!this._auto || !this._manager.globalScale)
            return;
        const value = this._target;
        this._manager._inhibitUpdates = true;
        for (const scale of this._manager.scales)
            scale.value = value;
        this._manager.globalScale.value = value;
        this._manager._inhibitUpdates = false;
    }

    _loadBias() {
        try {
            const text = new TextDecoder().decode(GLib.file_get_contents(this._file)[1]);
            const bias = parseFloat(text.match(/^bias (\S+)/)[1]);
            return bias >= 0.01 && bias <= 100 ? bias : 1;
        } catch {
            return 1;
        }
    }

    _userUpdate() {
        if (!this._auto || !this._manager.globalScale)
            return;
        this._bias = Math.max(MIN, this._manager.globalScale.value) / this._follower.level;
        this._scheduleSave();
    }

    _scheduleSave() {
        this._saveTimer ||= GLib.timeout_add_seconds(GLib.PRIORITY_DEFAULT, 2, () => {
            this._saveTimer = 0;
            this._saveBias();
            return GLib.SOURCE_REMOVE;
        });
    }

    _saveBias() {
        if (this._saveTimer)
            GLib.source_remove(this._saveTimer);
        this._saveTimer = 0;
        try {
            GLib.mkdir_with_parents(GLib.path_get_dirname(this._file), 0o700);
            GLib.file_set_contents(this._file, `bias ${this._bias.toFixed(4)}\n`);
        } catch (e) {
            console.warn(`pad-brightness: ${e.message}`);
        }
    }

    _appeared() {
        this._proxy = null;
        Gio.DBusProxy.new_for_bus(Gio.BusType.SYSTEM, Gio.DBusProxyFlags.NONE, null,
            NAME, PATH, NAME, this._cancellable, (_o, res) => {
                try {
                    this._proxy = Gio.DBusProxy.new_for_bus_finish(res);
                } catch (e) {
                    if (!e.matches(Gio.IOErrorEnum, Gio.IOErrorEnum.CANCELLED))
                        logError(e, 'pad-brightness');
                    return;
                }
                // 막 시작한 센서 서비스는 첫 측정 전에 0을 알려 준다
                this._zeroUntil = GLib.get_monotonic_time() + 5e6;
                this._proxy.connectObject('g-properties-changed', () => this._read(), this);
                this._switched();
            });
    }

    // 절전에서 깬 뒤에는 센서 서비스가 다시 시작한다. 그동안 마지막 밝기를 유지한다.
    _vanished() {
        this._proxy?.disconnectObject(this);
        this._proxy = null;
        this._claimed = false;
    }

    _claim(on) {
        if (!this._proxy || this._claimed === on)
            return;
        this._claimed = on;
        this._proxy.call(on ? 'ClaimLight' : 'ReleaseLight', null, Gio.DBusCallFlags.NONE, -1, null,
            (proxy, res) => {
                try {
                    proxy.call_finish(res);
                } catch (e) {
                    console.warn(`pad-brightness: ${e.message}`);
                }
            });
    }

    _switched() {
        const on = this._settings.get_boolean('ambient-enabled');
        this._claim(on);
        if (on) {
            this._read();
        } else {
            // 막대가 이미 지금 밝기라서 꺼도 화면이 뛰지 않는다
            this._stopTimer();
            this._lux = null;
            this._follower = new Follower();
        }
        this._manager._sync({showOSD: false});
    }

    _read() {
        const has = this._proxy?.get_cached_property('HasAmbientLight')?.unpack();
        const lux = this._proxy?.get_cached_property('LightLevel')?.unpack();
        if (!has || typeof lux !== 'number' || lux < 0 || !this._settings.get_boolean('ambient-enabled'))
            return;
        if (lux === 0 && GLib.get_monotonic_time() < this._zeroUntil)
            return;
        const first = this._lux === null;
        this._lux = lux;
        if (first) {
            this._follower.step(lux, 0);
            this._setSlider();
            this._manager._sync({showOSD: false});
        } else if (!this._timer) {
            this._last = GLib.get_monotonic_time();
            this._timer = GLib.timeout_add(GLib.PRIORITY_DEFAULT, STEP_MS, () => this._step());
        }
    }

    _step() {
        const now = GLib.get_monotonic_time();
        // 절전 뒤처럼 오래 비어도 한 번에 뛰지 않게
        const dt = Math.min(0.25, (now - this._last) / 1e6);
        this._last = now;
        const before = this._follower.level;
        const more = this._follower.step(this._lux, dt);
        if (this._follower.level !== before) {
            const bias = relaxBias(this._bias);
            if (bias !== this._bias) {
                this._bias = bias;
                this._scheduleSave();
            }
            this._setSlider();
            this._manager._sync({showOSD: false});
        }
        if (more)
            return GLib.SOURCE_CONTINUE;
        this._timer = 0;
        return GLib.SOURCE_REMOVE;
    }

    _stopTimer() {
        if (this._timer)
            GLib.source_remove(this._timer);
        this._timer = 0;
    }
}

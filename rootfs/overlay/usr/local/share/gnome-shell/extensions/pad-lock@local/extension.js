// SPDX-FileCopyrightText: 2026 birdhead76
// SPDX-License-Identifier: GPL-2.0-or-later
// GNOME의 전원 관리(gsd-power)는 ActiveChanged(true) 신호를 받는 즉시 화면을 끈다.
// 그 신호만 보내지 않으면 잠금은 그대로 되고 화면은 켜져 있다.
// 잠글 때 화면을 검게 칠하는 효과(fadeToBlack)도 뺀다.
// 1분 동안 입력이 없을 때 절전하는 것은 tb-powerkey가 맡는다.
import Gio from 'gi://Gio';
import * as Main from 'resource:///org/gnome/shell/ui/main.js';
import {Extension, InjectionManager} from 'resource:///org/gnome/shell/extensions/extension.js';

export default class PadLock extends Extension {
    enable() {
        this._injections = new InjectionManager();
        this._injections.overrideMethod(Gio.DBusExportedObject.prototype, 'emit_signal',
            original => function (name, params) {
                if (name === 'ActiveChanged' && params?.deepUnpack()[0] === true)
                    return;
                original.call(this, name, params);
            });
        this._injections.overrideMethod(Object.getPrototypeOf(Main.screenShield), '_resetLockScreen',
            original => function (params) {
                original.call(this, {...params, fadeToBlack: false});
            });
    }

    disable() {
        this._injections.clear();
        this._injections = null;
    }
}

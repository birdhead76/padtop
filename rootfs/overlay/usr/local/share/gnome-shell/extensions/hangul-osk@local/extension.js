// SPDX-FileCopyrightText: 2026 birdhead76
// SPDX-License-Identifier: GPL-2.0-or-later
import Clutter from 'gi://Clutter';
import Gio from 'gi://Gio';

import {Extension, InjectionManager} from 'resource:///org/gnome/shell/extensions/extension.js';
import {Keyboard} from 'resource:///org/gnome/shell/ui/keyboard.js';

// GNOME에는 kr-extended(터미널용) 자판이 없어 터미널에서는 영어 자판이 나온다.
// 그 이름으로 자판을 등록하면 GNOME이 스스로 찾아 쓴다.
export default class HangulOsk extends Extension {
    enable() {
        this._resource = Gio.Resource.load(this.dir.get_child('osk.gresource').get_path());
        Gio.resources_register(this._resource);

        this._injections = new InjectionManager();
        this._injections.overrideMethod(Keyboard.prototype, '_updateLayout', original => {
            return function (groupName, purpose) {
                const {URL, EMAIL, NORMAL} = Clutter.InputContentPurpose;
                // 주소·이메일 칸은 언어와 관계없이 영어 전용 자판을 쓰므로 한글일 때만 일반 자판으로 바꾼다.
                if (groupName?.startsWith('kr') && (purpose === URL || purpose === EMAIL))
                    purpose = NORMAL;
                original.call(this, groupName, purpose);
            };
        });
    }

    disable() {
        this._injections?.clear();
        this._injections = null;
        if (this._resource)
            Gio.resources_unregister(this._resource);
        this._resource = null;
    }
}

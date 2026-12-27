// SPDX-FileCopyrightText: 2026 birdhead76
// SPDX-License-Identifier: GPL-2.0-or-later
import Clutter from 'gi://Clutter';
import Gio from 'gi://Gio';

import {Extension, InjectionManager} from 'resource:///org/gnome/shell/extensions/extension.js';
import {Keyboard} from 'resource:///org/gnome/shell/ui/keyboard.js';
import * as PopupMenu from 'resource:///org/gnome/shell/ui/popupMenu.js';
import {InputSource, InputSourceManager, getInputSourceManager} from 'resource:///org/gnome/shell/ui/status/keyboard.js';
import GLib from 'gi://GLib';
import IBus from 'gi://IBus';

// 한글 입력기의 한글/영문 상태(InputMode). 정보가 아직 오지 않았으면 undefined.
function hangulMode(source) {
    let prop;
    for (let i = 0; (prop = source?.properties?.get(i)); i++) {
        if (prop.get_key() === 'InputMode')
            return prop;
    }
    return undefined;
}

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

        // 입력기 정보가 오기 전에는 GNOME의 getCurrentGroup이 오류로 멈춰 자판이 바뀌지 않는다. 그동안은 한글 자판을 보여 준다.
        this._injections.overrideMethod(Keyboard.prototype, '_updateKeys', original => {
            return function () {
                const controller = this._keyboardController;
                const source = controller._currentSource;
                if (source?.id !== 'hangul' || controller._inputSourceManager.currentSource?.properties) {
                    original.call(this);
                    return;
                }
                this._updateLayout(source.xkbId, controller.purpose);
                this._setActiveLevel('default');
            };
        });

        // 언어 메뉴에서 영어를 고르면 GNOME은 자판을 통째로 us로 바꾸고, 그러면 한글 입력기가 빠져 한글키가 동작하지 않는다.
        // 한글 입력기가 있으면 자판은 그대로 두고 입력기 안의 한/영 상태만 바꾼다(한글키를 누른 것과 같다).
        const ext = this;
        this._injections.overrideMethod(InputSourceManager.prototype, 'activateInputSource', original => {
            return function (source, interactive) {
                const hangul = Object.values(this.inputSources).find(s => s.id === 'hangul');
                const english = source.type === 'xkb' && source.id === 'us';
                if (!hangul || (source !== hangul && !english)) {
                    ext._clearTimer();
                    original.call(this, source, interactive);
                    return;
                }
                const want = english ? IBus.PropState.UNCHECKED : IBus.PropState.CHECKED;
                const ready = this.currentSource === hangul && hangulMode(hangul);
                // 저절로 다시 켜질 때(interactive가 아닐 때)의 한국어는 GNOME에 맡긴다.
                if (interactive && ready) {
                    ext._clearTimer();
                    ext._setMode(this, hangul, want);
                } else {
                    original.call(this, hangul, interactive);
                    if (interactive || english)
                        ext._setModeLater(this, hangul, want);
                }
                ext._sortRecent(this, source);
                if (interactive)
                    this._updateMruSettings();
            };
        });

        // 확장이 켜지기 전에 만들어진 항목은 원래 함수를 붙잡고 있으므로, 항목을 고를 때 항상 위 함수를 거치게 한다.
        this._injections.overrideMethod(InputSource.prototype, 'activate', () => {
            return function (interactive) {
                getInputSourceManager().activateInputSource(this, !!interactive);
            };
        });

        // Super+Space는 최근 목록의 두 번째를 고른다. 한글키로 바꾼 상태도 목록에 반영한다.
        this._injections.overrideMethod(InputSourceManager.prototype, '_switchInputSource', original => {
            return function (...args) {
                ext._sortRecent(this, ext._shown(this));
                original.apply(this, args);
            };
        });

        // 언어 메뉴의 점을 실제 한/영 상태에 맞춘다.
        this._injections.overrideMethod(Keyboard.prototype, '_popupLanguageMenu', original => {
            return function (keyActor) {
                original.call(this, keyActor);
                const manager = getInputSourceManager();
                const items = this._languagePopup._getMenuItems();
                const shown = ext._shown(manager);
                Object.values(manager.inputSources).forEach((s, i) =>
                    items[i]?.setOrnament(s === shown ? PopupMenu.Ornament.DOT : PopupMenu.Ornament.NO_DOT));
            };
        });

        // 이미 us 자판인 채로 로그인했으면 한글 입력기의 영문 상태로 옮긴다.
        const manager = getInputSourceManager();
        if (manager.currentSource?.id === 'us')
            manager.activateInputSource(manager.currentSource, false);
    }

    // 사용자에게 보이는 언어: 한글 입력기의 영문 상태이면 영어 항목
    _shown(manager) {
        const current = manager.currentSource;
        if (current?.id !== 'hangul' || hangulMode(current)?.get_state() !== IBus.PropState.UNCHECKED)
            return current;
        return Object.values(manager.inputSources).find(s => s.type === 'xkb' && s.id === 'us') ?? current;
    }

    _sortRecent(manager, source) {
        if (source)
            manager._mruSources = [source, ...manager._mruSources.filter(s => s !== source)];
    }

    // InputMode를 누르면 상태가 뒤집히므로 다를 때 한 번만 누른다.
    _setMode(manager, hangul, want) {
        if (hangulMode(hangul).get_state() !== want)
            manager._ibusManager.activateProperty('InputMode', want);
    }

    // 입력기를 다시 설정하는 도중에 누르면 먹지 않으므로 새 상태를 알려 올 때까지 기다린다(최대 10초).
    _setModeLater(manager, hangul, want) {
        this._clearTimer();
        let tries = 0;
        this._timer = GLib.timeout_add(GLib.PRIORITY_DEFAULT, 500, () => {
            if (manager.currentSource === hangul && !hangulMode(hangul) && ++tries < 20)
                return GLib.SOURCE_CONTINUE;
            this._timer = 0;
            if (manager.currentSource === hangul && hangulMode(hangul))
                this._setMode(manager, hangul, want);
            return GLib.SOURCE_REMOVE;
        });
    }

    _clearTimer() {
        if (this._timer)
            GLib.source_remove(this._timer);
        this._timer = 0;
    }

    disable() {
        this._clearTimer();
        this._injections?.clear();
        this._injections = null;
        if (this._resource)
            Gio.resources_unregister(this._resource);
        this._resource = null;
    }
}

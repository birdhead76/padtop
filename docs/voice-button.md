# Voice button / 음성 버튼

A GNOME 50 extension that shows a round microphone button while a terminal or the Claude desktop app has the focus, so that you can talk to Claude on a tablet without a keyboard.

| Action | Result |
|---|---|
| Tap in a terminal | types Space, the voice key of Claude Code (turn on `/voice tap` there first; the default hold mode does not fit a tap) |
| Tap in the Claude app | types Ctrl+D, which starts dictation. The second tap stops it and presses Enter about 1.5 seconds after the app lets go of the microphone |
| Drag | moves the button |
| Long press | puts the button in the dock. Tap the dock icon to bring it back |

The button only types keys. It does not record sound itself. The message is **sent without asking**; to stop that, tap again or switch to another window within the 1.5 seconds. In a terminal it types Space whatever program is running.

It is installed with the image but not switched on. On any GNOME 50 desktop, from this repository:

```sh
mkdir -p ~/.local/share/gnome-shell/extensions ~/.local/share/applications
cp -r rootfs/overlay/usr/local/share/gnome-shell/extensions/voice-button@local ~/.local/share/gnome-shell/extensions/
cp rootfs/overlay/usr/local/share/applications/voice-button.desktop ~/.local/share/applications/
# log out and in again, then:
gnome-extensions enable voice-button@local
```

## 한국어

터미널이나 Claude 앱을 쓰는 동안 화면에 동그란 마이크 버튼을 띄우는 GNOME 50 확장입니다. 키보드 없이 태블릿에서 Claude와 말로 일할 때 씁니다.

- **터미널에서 누르기**: 스페이스를 입력합니다. Claude Code의 음성 키라서 먼저 `/voice tap`으로 켜 두어야 합니다
- **Claude 앱에서 누르기**: Ctrl+D로 받아쓰기를 시작합니다. 다시 누르면 멈추고, 앱이 마이크를 놓은 뒤 약 1.5초가 지나면 Enter를 눌러 보냅니다
- **끌기**: 버튼 옮기기 / **길게 누르기**: 하단바에 넣기(하단바 아이콘을 누르면 다시 나옴)

버튼은 키만 입력하고 직접 녹음하지 않습니다. 글은 **확인 없이 바로 전송**됩니다. 막으려면 1.5초 안에 버튼을 다시 누르거나 다른 창으로 옮기세요. 설치 방법은 위의 명령과 같습니다.

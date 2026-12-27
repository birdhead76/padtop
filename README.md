# PadTop

**Develop, play and work with AI, on a tablet.**
PadTop turns the **Lenovo Xiaoxin Pad Pro 12.7 2023 (TB371FC**, Snapdragon 870) into a small Linux laptop: mainline Linux 7.3 and Ubuntu 26.04 LTS with the GNOME 50 desktop, not Android and not a container.

[한국어 설명](README.ko.md) · **[Install it step by step](docs/INSTALL.md)** · [Where everything came from](docs/CREDITS.md)

## What it is for

- **Develop.** A normal Ubuntu for arm64: terminal, compilers, Git, Python, Node.js, apt and Flatpak. Plug in a USB-C hub for wired network, keyboard, mouse and storage, or work on a bigger machine through remote desktop
- **Work with AI.** AI coding agents run in the tablet's own terminal, side by side in one window: Claude Code and others. PadTop itself was made by one person working with Claude AI agent
- **Play.** Valve's arm64 Steam with FEX runs x86-64 Linux games. Football Manager 2018 is the one we have tried and played
- **Everyday use.** Touch, on-screen keyboard, automatic rotation and brightness, cameras, YouTube decoded by the video chip, sleep on the power button, and unlocking with your face

> **Warning.** This is one person's working setup, not an installer. Unlocking the bootloader wipes the tablet, and a wrong write can brick it. Make a full EDL backup of *your own* device first, never write to `xbl` or `abl`, and never relock the bootloader. Only one tablet has been tested (Chinese model, Tianma panel, stock ZUI 16.0.474). The Lenovo Tab P12 (TB370FU) is a different, MediaTek device.

## What works

| Part | State |
|---|---|
| Display 2944x1840, touch, on-screen keyboard | works. The fix for the Hangul key after choosing English in the keyboard menu was tested on a PC only, not yet on the tablet |
| GPU (Adreno 650, Freedreno) | works; Blender's rendered viewport on Vulkan hangs the GPU |
| Wi-Fi, Bluetooth | works |
| Speakers (4), one built-in microphone | works, with speaker protection |
| Front and rear cameras, rear autofocus | works |
| Voice button for Claude Code and the Claude app | works, not switched on by default: [docs/voice-button.md](docs/voice-button.md) |
| Rotation and light sensors, automatic brightness | works (needs your own firmware files) |
| Hardware video decoding (H.264, HEVC, VP9) | works, also for YouTube in Chrome |
| USB-C hub: Ethernet, USB 3 storage, keyboard, mouse | works |
| Charging | 9 V 3 A USB PD, about 12 W into the battery. The app icon shows the level and the charging speed |
| Suspend | works; about 90 mA in one 10-minute test. The battery does not charge while suspended |
| Face unlock of the lock screen | works in normal light; **no photo protection**, fails in the dark |
| x86-64 Linux games through Steam + FEX | one game tested |
| Vibration | the tablet has no motor |
| SMB1396 charge pump (PPS fast charging) | driver included, **never switched on**. Experimental |

## What is in here

| Folder | Contents |
|---|---|
| `docs` | Installation, sources and findings |
| `kernel` | `prepare.sh` fetches Linux 7.3 and the [cyjin-yl](https://github.com/cyjin-yl/tb371fc-mainline) port, then applies `padtop-v7.3.patch`. `patches` has most of the same changes one by one, to read |
| `firmware` | Takes the firmware out of your own backup |
| `kernel/modules` | Charger, charge pump, fastrpc fix, read-only power registers |
| `kernel/boot` | Boot image script and init |
| `rootfs` | Ubuntu image build and all configuration files |
| `tools/libcamera-af`, `tools/camera-rotate` | Autofocus, colour and rotation for libcamera |
| `tools/sensors` | Sensor patches |
| `tools/mutter-touchfix`, `tools/ding-touch`, `tools/gtk3-longpress` | Touch fixes for GNOME |
| `tools/steam` | Steam on arm64 |

Related: [pad-face](https://github.com/birdhead76/pad-face) (face unlock) and [pad-charge](https://github.com/birdhead76/pad-charge) (charging status).

## What is not in here

Firmware, sensor configuration, camera colour tables, stock images and ready-made boot images belong to Lenovo or Qualcomm. The scripts take what is needed from **your own backup** instead. Most code comments are in Korean.

## Thanks

This stands on other people's work, above all [cyjin-yl's TB371FC mainline port](https://github.com/cyjin-yl/tb371fc-mainline), [denzi2406's Tab S7+ work](https://github.com/denzi2406/tab-s7plus-linux) and [stoicocimihaita's Lenovo Q706F port](https://github.com/stoicocimihaita/ubuntu-desktop-lenovo-q706f). The full list, with what we took from each, is in [docs/CREDITS.md](docs/CREDITS.md).

## License

**MIT License** ([LICENSE](LICENSE)) for what we wrote ourselves: build scripts, most configuration, small tools and documentation.

Parts that build on other projects keep the license of those projects:

| Part | License |
|---|---|
| `kernel/` patches, modules, device trees, configuration | GPL-2.0-only |
| `kernel/boot/init`, `kernel/boot/cmdline.txt` and the ALSA files `TB371FC*.conf`, based on cyjin-yl's | AGPL-3.0-only |
| `pad-cp-policy` and its test, after stoicocimihaita's | GPL-3.0-only |
| GNOME Shell extensions, mutter patches | GPL-2.0-or-later |
| Sensor patches | GPL-3.0-or-later; the iio-sensor-proxy one GPL-3.0-only |
| Desktop icons patch | GPL-3.0-only |
| libcamera patch | LGPL-2.1-or-later |
| VA-API patch, PipeWire camera plugin | MIT, by their authors |

Each file names its license, or [REUSE.toml](REUSE.toml) does; the texts are in [LICENSES](LICENSES). Lenovo, Qualcomm, Ubuntu, GNOME, Steam and other names are trademarks of their owners. This project is not affiliated with any of them.

Made by birdhead76 together with Claude AI agent.

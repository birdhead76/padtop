# Where things came from / 참고한 것들

PadTop is mostly a careful assembly of other people's work. This lists what we used, and how. Reports are their authors' own; we say so when we checked something ourselves.

## Code we build on

| Project | What we took | Where it is here |
|---|---|---|
| [Linux](https://www.kernel.org) 7.3 | The kernel, and later iris (video) fixes from mainline | `kernel/prepare.sh`, `kernel/patches/01`-`10`, `15`, `16` |
| [cyjin-yl/tb371fc-mainline](https://github.com/cyjin-yl/tb371fc-mainline) at `8d66fdd` | **The TB371FC port itself**: board device tree, display, touch, audio, charger, cameras; image tools; the order of the display start-up; fastrpc fixes 0051 and 0052 | `kernel/prepare.sh` downloads it; `kernel/boot/init`; `kernel/modules/fastrpc` |
| [cyjin-yl/tb371fc-index](https://github.com/cyjin-yl/tb371fc-index) | Hardware facts and pitfalls; the analysis of the CPU hang | device tree, fastrpc fix |
| [denzi2406/tab-s7plus-linux](https://github.com/denzi2406/tab-s7plus-linux) | VA-API driver `vaapi-msm`, iris patches, sensor patches for libssc and hexagonrpc, ideas from the libcamera patches | `tools/vaapi`, `kernel/patches/18`-`21`, `tools/sensors` |
| [stoicocimihaita/ubuntu-desktop-lenovo-q706f](https://github.com/stoicocimihaita/ubuntu-desktop-lenovo-q706f) | 9 V USB PD charging (patches 0116, 0138), SMB1396 driver, PPS control idea | `kernel/modules/pm8150b-charger`, `kernel/modules/smb1396`, `pad-cp-policy` |
| [smith-dog/kernel-tb371fc](https://github.com/smith-dog/kernel-tb371fc) | Stock charging and temperature rules; proof that USB host mode works | charging limits |
| [hexagonrpc](https://github.com/linux-msm/hexagonrpc), [libssc](https://codeberg.org/DylanVanAssche/libssc), [iio-sensor-proxy](https://gitlab.freedesktop.org/hadess/iio-sensor-proxy) | Sensors | `tools/sensors/patches` |
| [libcamera](https://libcamera.org), [PipeWire](https://pipewire.org) | Cameras | `tools/libcamera-af`, `tools/camera-rotate` |
| [mutter](https://gitlab.gnome.org/GNOME/mutter), [Desktop Icons NG](https://gitlab.com/rastersoft/desktop-icons-ng) | Desktop | `tools/mutter-touchfix`, `tools/ding-touch` |
| [LSP plugins](https://lsp-plug.in) | Speaker protection | `50-tb371fc-speaker.conf` |
| [Valve Steam for arm64](https://store.steampowered.com), [FEX](https://fex-emu.com), [krosylight's notes](https://codeberg.org/krosylight/arch-linux-aarch64-notes/wiki/Setting-up-Steam-linuxarm64) | Games | `tools/steam` |
| [bkerler/edl](https://github.com/bkerler/edl) | Backup | `tools/backup_edl.py` calls it |

## Read for facts and ideas

| Source | What we learned |
|---|---|
| [XDA: TB371FC thread](https://xdaforums.com/t/tb371fc-xiaoxin-pad-pro-2023-12-7-sharing-and-support.4642987/) | Device basics |
| [LarrysGIT/Root_TB371FC](https://github.com/LarrysGIT/Root_TB371FC) | Unlocking; issue #7: flashing over EDL while locked leaves the tablet unbootable |
| [kandilmh/TB371fc-relock](https://github.com/kandilmh/TB371fc-relock) | Mirror of the stock 16.0.474 package. We used it for analysis only. Do not relock |
| [tb371fc-desktop/devicetree](https://github.com/tb371fc-desktop/devicetree) | Stock device tree in readable form |
| [omnipha/linux-qualcomm-sm8250 #22](https://github.com/omnipha/linux-qualcomm-sm8250/issues/22) | A hub needs `try-power-role = "sink"` to charge |
| [darknagel/oneplus-instantnoodlep-nura-unofficial #29](https://github.com/darknagel/oneplus-instantnoodlep-nura-unofficial/issues/29) | Video hang at end of stream. We could not reproduce it; our hang came from seeking (patch 17) |
| [riverzhou/kernel-Y700-g1](https://github.com/riverzhou/kernel-Y700-g1) | Second report of 9 V 3 A charging |
| [Kumar-Jy/xiaomi-nabu-ubuntu](https://github.com/Kumar-Jy/xiaomi-nabu-ubuntu), mainline `sm8250-xiaomi-elish`, [postmarketOS wiki](https://wiki.postmarketos.org) | USB-C on sibling tablets |

## Our own findings

- **Video hang when seeking**: internal buffers were allocated again on every seek and never returned (`17`); a late buffer after a seek stopped the stream (`25`)
- **Black screen on 7.3**: DSC slice width was rounded down. The fix is a backport from 7.3.9
- **CPU hang**: fastrpc from 7.3.10 gives the ADSP memory that our device tree marks `reusable`. Our module refuses to do that
- **Front camera**: the gain register is 0x0212, not 0x0204, and the colour order is SGBRG (`23`)
- **USB 3 through the hub** needs PS5169 switched on for plain USB too (`24`). `maximum-speed = "super-speed"` in the device tree stops the boot
- **Quiet speakers and noisy microphone**: 24-bit streams are shifted; both are fixed to 16 bit
- **Sensor chip restarts**: it writes about 266 files at start and gives up when storage is slow, so they are kept in memory
- **GNOME crash on touch**: a missing check in mutter 50.1
- Things that do not work: Blender's rendered viewport on Vulkan (GPU hang), DMABuf display in WebKit, telling a photo from a face with one camera in one second

## 한국어 요약

위 표가 참고한 프로젝트와 가져온 내용입니다. 특히 **cyjin-yl의 TB371FC 포팅**이 이 프로젝트의 바탕이고, 영상 칩은 denzi2406, 고속 충전은 stoicocimihaita의 작업을 이어받았습니다. "Our own findings"는 이 태블릿에서 직접 찾아 고친 문제들입니다.

## Licenses of the main sources

| Project | License |
|---|---|
| Linux kernel, and the kernel patches of every project here | GPL-2.0-only |
| cyjin-yl/tb371fc-mainline, own tools and settings | AGPL-3.0-only |
| denzi2406/tab-s7plus-linux | GPL-2.0-only; its `vaapi-msm` MIT |
| stoicocimihaita/ubuntu-desktop-lenovo-q706f, scripts | GPL-3.0 |

Which license applies to which file here: see the table in [README.md](../README.md#license) and [REUSE.toml](../REUSE.toml).

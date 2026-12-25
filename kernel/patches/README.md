# Where these patches come from

`kernel/prepare.sh` applies `padtop-v7.3.patch`, which contains all of them. They are listed here one by one so that the authors stay visible. All are GPL-2.0-only.

| Patch | Author or origin |
|---|---|
| 01-10, 15, 16 | Mainline Linux (iris). The author is named in each file |
| 11 | [cyjin-yl/tb371fc-mainline](https://github.com/cyjin-yl/tb371fc-mainline), patch 0015 |
| 12, 23 | PadTop, on cyjin-yl's hi1339 driver; 23 replaces 12. cyjin-yl found the same colour order independently (0024, 0047) |
| 17, 25 | PadTop |
| 18, 19 | [denzi2406/tab-s7plus-linux](https://github.com/denzi2406/tab-s7plus-linux), patches 0011 and 0012 |
| 20, 21 | From the same project (denzi2406), adapted to 7.3 |
| 22, 24 | PadTop, on the gt9772 and PS5169 drivers in cyjin-yl's series |
| 26 | PadTop, following 0116 and 0138 of [stoicocimihaita/ubuntu-desktop-lenovo-q706f](https://github.com/stoicocimihaita/ubuntu-desktop-lenovo-q706f), on cyjin-yl's charger driver |

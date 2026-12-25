# Installing PadTop, step by step

[한국어](INSTALL.ko.md)

Tested on one tablet: TB371FC, Chinese model, ZUI 16.0.474, active slot `_b`, Tianma panel, "QS" speakers. If yours differs, stop and compare before each write.

**What gets written to the tablet:** only `recovery_b`. Ubuntu itself lives on a microSD card, and Android stays in place. Using the internal storage for Linux is optional (step 8) and removes your Android data.

You need: a PC with x86-64 Linux (Ubuntu 24.04 or later; step 4 needs about 40 GB), a USB **data** cable, a microSD card of 16 GB or more, a USB card reader.

## 1. Before anything else

1. Do not update ZUI. Turn off the updater: `adb shell pm disable-user --user 0 com.lenovo.ota`
2. Note the Bluetooth address (Settings > About > Status) for step 3.
3. Check the slot: `adb shell getprop ro.boot.slot_suffix`. This guide assumes `_b`.

## 2. Full backup over EDL

Works while the bootloader is still locked. On the locked tablet the loader refused nothing we read, but it contains checks that appear to refuse writes, so a backup may only be restorable after unlocking.

1. Install [bkerler/edl](https://github.com/bkerler/edl). Get a firehose loader for SM8250 (`prog_firehose_ddr.elf`) from a stock TB371FC package.
2. `sudo systemctl stop ModemManager`, then `adb reboot edl`
3. Try reading first: `edl printgpt --memory=ufs --loader=LOADER`
4. `python3 -I tools/backup_edl.py /path/to/edl LOADER backup` (about 15 GB, without userdata; checks sizes and hashes)
5. Leave EDL: `edl reset --resetmode=reset --loader=LOADER`

Keep the backup. It holds serial numbers and calibration that exist nowhere else, so never publish it.

## 3. Unlock the bootloader

**This wipes the tablet.** Request `sn.img` for your serial number at <https://www.zui.com/iunlock> (choose `Lenovo平板`; a non-Gmail address worked; there is a daily limit). Then:

```
adb reboot bootloader
fastboot flash unlock sn.img
fastboot getvar unlocked
```

If the tablet shows `Can't load Android system`, choose `Factory data reset`. Turn the updater off again (step 1). **Never relock.**

## 4. Build

```
sudo apt install git build-essential bc bison flex libssl-dev libelf-dev dwarves cpio kmod python3 curl zstd \
  gcc-aarch64-linux-gnu device-tree-compiler mmdebstrap qemu-user-static binfmt-support uidmap ubuntu-keyring \
  e2fsprogs mtools linux-firmware libgtk-3-dev libglib2.0-dev-bin pkgconf dpkg-dev patch adb fastboot

git clone https://github.com/birdhead76/padtop.git && cd padtop
kernel/prepare.sh                    # Linux 7.3 + cyjin-yl's TB371FC series + our patch
kernel/build.sh                      # kernel, device trees, modules
firmware/extract.sh /path/to/backup  # firmware from your own backup
echo AA:BB:CC:DD:EE:FF > firmware/bd-address   # your address from step 1
tools/fetch-sources.sh               # pinned sources + our patches
tools/build-all.sh                   # camera, sensors, video, touch fixes (slow: emulated arm64)
kernel/boot/build-image.sh padtop-recovery_b.img
rootfs/build.sh                      # Ubuntu 26.04 image: rootfs/work/tbroot.img
```

The login name is `pad`. The password is random and is written to `rootfs/login.txt`. The desktop logs in automatically; to change that, edit `rootfs/overlay/etc/gdm3/custom.conf` before building.

## 5. microSD

`sudo rootfs/install-sd.sh /dev/sdX` erases that card, writes the image and reads it back. Put the card in the tablet.

## 6. Boot image

```
adb reboot bootloader
for i in $(seq 50); do fastboot getvar unlocked || break; done   # the link must be stable
fastboot stage padtop-recovery_b.img                             # to memory only; repeat 3 times
fastboot flash recovery_b padtop-recovery_b.img
fastboot reboot recovery
```

If any of the first two steps fails, change the cable or port (USB 2.0 is fine) and do not flash. The image must be smaller than 100 MiB; the script checks this.

## 7. First boot

- The desktop appears after about a minute. Over USB the tablet is `192.168.77.1`: `ssh pad@192.168.77.1`
- **Change the password** (`passwd`): SSH accepts password logins
- To fastboot from Linux: `systemctl reboot --reboot-argument=bootloader`

## 8. Optional: use the internal storage for Linux

**This deletes the Android user data.** Only the `userdata` partition may be used; the boot script makes every other internal partition read-only.

```
sudo -i
D=/dev/disk/by-partlabel/userdata; readlink -f $D      # check it before the next line
mkfs.ext4 -L tbdata $D
mount LABEL=tbdata /mnt/data; cd /mnt/data
mkdir -p data/flatpak data/system/journal data/system/coredump
cp -a /opt opt; cp -a /usr/local local; chown pad:pad data
reboot
```

## 9. Going back

- Bad image, black screen: unplug USB, hold power + volume down for 12 seconds, then volume up + power for the `START` (fastboot) screen, plug USB in and flash the previous image. With USB plugged in, volume up enters EDL instead.
- Back to Android recovery: flash `lun0/recovery_b.bin` from **your** backup to `recovery_b`. If you did step 8, Android also needs a factory data reset. We have not needed to do this ourselves.

## What was checked

On our build PC, starting from an empty folder with only these files: the kernel source tree is identical to the one running on our tablet, and the firmware script reproduces our firmware and sensor files byte for byte. `tools/build-all.sh` and `rootfs/build.sh` also run to the end and give a complete Ubuntu image, with the same packages and settings as ours apart from later additions. On a 64-thread PC they took about 1 h 40 min and 50 min, most of it arm64 emulation. The images from this test were not booted. **Nobody has yet installed a second tablet with this guide.** Two differences from our own tablet: the camera colour tables are not included (colours are less accurate, above all on the front camera), and [pad-face](https://github.com/birdhead76/pad-face) is installed separately.

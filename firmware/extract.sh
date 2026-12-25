#!/bin/bash
# Takes the firmware out of YOUR OWN EDL backup. Nothing here may be published.
#   firmware/extract.sh BACKUP_DIR      (made by tools/backup_edl.py; run kernel/prepare.sh first)
# Needs: e2fsprogs, mtools, zstd, linux-firmware (Ubuntu 24.04 or later)
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); B=$(realpath "${1:?usage: extract.sh BACKUP_DIR}"); M=$H/../kernel/tb371fc-mainline/tools
SLOT=${SLOT:-b}; umask 077; mkdir -p "$H/raw/vendor" "$H/raw/image"
R=$H/raw; T=$H/tree; D=$T/qcom/sm8250/lenovo/tb371fc
mkdir -p "$D" "$T/lenovo/tb371fc" "$T/ath11k/QCA6390/hw2.0" "$T/qca" "$T/hi1339"
V=$H/vendor.img
[ -s "$V" ] || python3 -I "$H/unpack-super.py" "$B/lun0/super.bin" vendor_$SLOT "$V"
dump(){ debugfs -R "dump $1 $2" "$V" 2>/dev/null; [ -s "$2" ] || { echo "missing in vendor: $1"; exit 1; }; }
for f in a650_zap.mdt a650_zap.b00 a650_zap.b01 a650_zap.b02 novatek_ts_fw_boe_6.bin novatek_ts_tm_fw_6.bin tfa98xx_QS.cnt tfa98xx_YC.cnt; do dump /firmware/$f "$R/vendor/$f"; done
dump /lib64/camera/com.qti.sensormodule.AX6637_txd_hi1339_front.bin "$R/vendor/hi1339.bin"
for n in adsp cdsp slpi venus; do
	mcopy -n -o -i "$B/lun4/modem_$SLOT.bin" "::/image/$n.*" "$R/image/"
	python3 -I "$M/pil-squash.py" "$R/image/$n.mdt" "$D/$n.mbn"
done
python3 -I "$M/pil-squash.py" "$R/vendor/a650_zap.mdt" "$D/a650_zap.mbn"
cp "$R"/vendor/novatek_ts_*_6.bin "$T/lenovo/tb371fc/"
python3 -I "$M/camx-init.py" "$R/vendor/hi1339.bin" 0x0790 "$T/hi1339/tb371fc-init.bin"
F=${LINUX_FIRMWARE:-/usr/lib/firmware}
for p in qcom/a650_sqe.fw qcom/a650_gmu.bin ath11k/QCA6390/hw2.0/{amss,m3,board-2}.bin qca/htbtfw20.tlv qca/htnv20.bin; do
	if [ -f "$F/$p.zst" ]; then zstd -qdfc "$F/$p.zst" > "$T/$p"; elif [ -f "$F/$p" ]; then cp "$F/$p" "$T/$p"; else echo "missing in linux-firmware: $p"; exit 1; fi
done

# Sensors: DSP libraries, configuration and this tablet's own calibration
S=$H/sensors; rm -rf "$S"; Q=$S/usr/share/qcom/sm8250/lenovo/tb371fc; X=$(mktemp -d); trap 'rm -rf "$X"' EXIT
mkdir -p "$Q/dsp" "$Q/sensors" "$Q/socinfo" "$S/var/lib/hexagonrpcd"
debugfs -R "rdump /sdsp $X" "$B/lun4/dsp_$SLOT.bin" >/dev/null 2>&1
debugfs -R "rdump /etc/sensors $X" "$V" >/dev/null 2>&1
mkdir "$X/p"; debugfs -R "rdump /sensors $X/p" "$B/lun0/persist.bin" >/dev/null 2>&1
rm "$X/sdsp/sns_bring_to_ear.so" "$X/sdsp/wigig_sensing.so"	# reading these makes the sensor chip restart
cp -r "$X/sdsp" "$Q/dsp/"; cp -r "$X/sensors/config" "$Q/sensors/"; cp "$X/sensors/sns_reg_config" "$Q/sensors/sns_reg.conf"
ln -s /run/hexagonrpcd/sensors-registry "$Q/sensors/registry"
cp -r "$X/p/sensors/registry" "$S/var/lib/hexagonrpcd/sensors-registry"
i=("hw_platform QRD" "platform_subtype Unknown" "platform_subtype_id 0" "platform_version 0" "revision 2.1" "soc_id 356")
for l in "${i[@]}"; do echo "${l#* }" > "$Q/socinfo/${l%% *}"; done
[ -s "$H/bd-address" ] || echo "note: write your Bluetooth address (Android: Settings > About > Status) to firmware/bd-address"
echo "firmware ready: $T, $S"

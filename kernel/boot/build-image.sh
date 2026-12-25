#!/bin/bash
# Makes the recovery_b image from kernel/build.sh output. Writes nothing to the tablet.
#   kernel/boot/build-image.sh OUT.img
# DTB=sm8250-lenovo-tb371fc-otg3-pps.dtb (default: USB-C hub + 9 V charging)
set -euo pipefail
IMG=$(realpath -m "$1"); H=$(cd "$(dirname "$0")" && pwd); P=$H/../tb371fc-mainline; OUT=${O:-$H/../out}; FW=$H/../../firmware/tree; BB=$H/busybox-arm64
BDADDR=$H/../../firmware/bd-address; [ -s "$BDADDR" ] || BDADDR=
REL=$(cat "$OUT/include/config/kernel.release")
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
X=$W/x; mkdir -p "$X"/{bin,lib/firmware,"lib/modules/$REL"}
install -m755 "$BB" "$X/bin/busybox"; install -m755 "$H/init" "$X/init"
S=$H/../modroot/lib/modules/$REL
cp "$S"/modules.{builtin,builtin.modinfo,order} "$X/lib/modules/$REL/"
for m in phy-qcom-snps-femto-v2 phy-qcom-qmp-combo qcom-pon qcom-refgen-regulator tb371fc-ktz8866 panel-novatek-nt36523 msm; do
	/sbin/modprobe -d "$H/../modroot" -S "$REL" --show-depends "$m"
done | awk '$1=="insmod"{print $2}' | sort -u | while read -r k; do
	r=${k#*/lib/modules/$REL/}; install -D -m644 "$k" "$X/lib/modules/$REL/$r"
done
/sbin/depmod -b "$X" "$REL"
mkdir -p "$X/lib/firmware/qcom/sm8250/lenovo/tb371fc"
cp "$FW"/qcom/a650_* "$X/lib/firmware/qcom/"; cp "$FW/qcom/sm8250/lenovo/tb371fc/a650_zap.mbn" "$X/lib/firmware/qcom/sm8250/lenovo/tb371fc/"
(cd "$X" && find . | LC_ALL=C sort | cpio -o -H newc -R 0:0 2>/dev/null | gzip -9) > "$W/rd.gz"
gzip -9 -c "$OUT/arch/arm64/boot/Image" > "$W/k.gz"
D=$OUT/arch/arm64/boot/dts/qcom/${DTB:-sm8250-lenovo-tb371fc-otg3-pps.dtb}
if [ -n "$BDADDR" ]; then python3 -I "$P/tools/dtb-set-bdaddr.py" "$D" "$BDADDR" "$W/bd.dtb"; D=$W/bd.dtb; fi
python3 -I "$P/tools/pack.py" pack --kernel "$W/k.gz" --ramdisk "$W/rd.gz" --dtb "$D" --cmdline "$(tr -d '\n' < "$H/cmdline.txt")" --output "$IMG"
sz=$(stat -c %s "$IMG"); [ "$sz" -le $((99*1024*1024)) ] || { echo "too large: $sz"; exit 1; }
echo "release $REL, ramdisk modules $(find "$X/lib/modules" -name '*.ko' | wc -l), image $sz bytes"; sha256sum "$IMG"

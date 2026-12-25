#!/bin/bash
# Cross-builds the kernel, device trees and the extra modules on an x86-64 PC. Result: kernel/out, kernel/modroot
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); O=${O:-$H/out}; X=${CROSS_COMPILE:-aarch64-linux-gnu-}
M=(make -C "$H/linux" O="$O" ARCH=arm64 CROSS_COMPILE="$X" -j"$(nproc)")
mkdir -p "$O"; [ -s "$O/.config" ] || cp "$H/tb371fc.config" "$O/.config"
"${M[@]}" olddefconfig
"${M[@]}" Image modules dtbs
rm -rf "$H/modroot"
"${M[@]}" INSTALL_MOD_PATH="$H/modroot" INSTALL_MOD_STRIP=1 modules_install
R=$(cat "$O/include/config/kernel.release"); L=$H/modroot/lib/modules/$R; rm -f "$L/build" "$L/source"
# Four modules live outside the kernel tree. They replace or join the ones just installed, signed with the key of this build.
add(){ # folder file destination [make arguments]
	"${M[@]}" M="$H/modules/$1" "${@:4}" modules
	mkdir -p "$L/$3"; "${X}strip" --strip-debug -o "$L/$3/$2" "$H/modules/$1/$2"
	"$O/scripts/sign-file" sha512 "$O/certs/signing_key.pem" "$O/certs/signing_key.x509" "$L/$3/$2"
}
add fastrpc fastrpc.ko kernel/drivers/misc
add pm8150b-charger qcom_pm8150b_charger.ko kernel/drivers/power/supply
add smb1396 qcom_smb1396_cp.ko kernel/drivers/power/supply KBUILD_EXTRA_SYMBOLS="$H/modules/pm8150b-charger/Module.symvers"
add pad-power-regs pad_power_regs.ko updates
/sbin/depmod -b "$H/modroot" "$R"
echo "kernel $R ready"

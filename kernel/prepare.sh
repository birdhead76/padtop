#!/bin/bash
# Creates kernel/linux: v7.3 + the cyjin-yl TB371FC series (pinned) + the PadTop changes.
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); cd "$H"
PORT=8d66fdd7d3ef879a5cb0364d6e83bc5c98be1825
[ ! -e linux ] || { echo "kernel/linux already exists"; exit 1; }
[ -d tb371fc-mainline ] || git clone ${PORT_URL:-https://github.com/cyjin-yl/tb371fc-mainline.git} tb371fc-mainline
git -C tb371fc-mainline checkout -q $PORT
git clone --depth 1 --branch v7.3 ${LINUX_URL:-https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git} linux
cd linux
git config user.name padtop; git config user.email padtop@localhost
git am -q ../tb371fc-mainline/patches/tb371fc/*.patch
git apply --index ../padtop-v7.3.patch
git commit -qm "PadTop changes for TB371FC"
echo "kernel/linux is ready"

#!/bin/bash
# 사용: build.sh <pipewire 1.6.2 소스 폴더> <libcamera-dev를 푼 폴더와 .so가 있는 폴더>. 결과: libspa-libcamera.so (arm64)
set -euo pipefail
H=$(cd "$(dirname "$0")" && pwd); W=$(mktemp -d /var/tmp/spa.XXXX); chmod 777 $W
trap 'mmdebstrap --unshare-helper rm -rf $W/root || true; rm -rf $W' EXIT
mkdir $W/s; cp -r "$1/spa/include" $W/s/spa; cp -r "$1/spa/plugins/libcamera" $W/s/p; cp "$H/libcamera-source.cpp" $W/s/p/; cp -r "$2/dev/usr/include/libcamera" $W/s/lc; cp "$2"/*.so.0.7 $W/s/
printf '#pragma once\n#include <fcntl.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <unistd.h>\n' > $W/s/pre.h
cat > $W/s/b.sh <<'E'
set -ex; cd /s/p; F="-O2 -fPIC -include /s/pre.h -I/s/spa -I/s/lc -fvisibility=hidden -DNDEBUG"
gcc -std=gnu11 $F -c libcamera.c -o a.o
for f in manager device source; do g++ -std=c++20 -fno-rtti -fno-exceptions -Wno-missing-field-initializers $F -c libcamera-$f.cpp -o $f.o; done
g++ -shared -o /s/out.so *.o /s/libcamera.so.0.7 /s/libcamera-base.so.0.7 -lpthread -Wl,--no-undefined; strip /s/out.so
E
tar -C $W -cf $W/s.tar s; cp "$H/../libcamera-af/base.tar" $W/base.tar; chmod 644 $W/*.tar
mmdebstrap --unshare-helper sh -ec "mkdir $W/root; tar -C $W/root --exclude='./dev/*' -xf $W/base.tar; tar -C $W/root -xf $W/s.tar; touch $W/root/dev/null; mount --bind /dev/null $W/root/dev/null; chroot $W/root sh /s/b.sh; cp $W/root/s/out.so $W/out.so; chmod 644 $W/out.so"
cp $W/out.so "$H/libspa-libcamera.so"; echo DONE

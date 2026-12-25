#!/bin/bash
# 서버에서 교차 컴파일. GTK 3은 패드의 것을 쓴다(실행할 때 이미 올라와 있음).
set -e; cd "$(dirname "$0")"
/usr/bin/aarch64-linux-gnu-gcc -O2 -Wall -Wextra -Wno-unused-parameter -fPIC -shared $(pkg-config --cflags gtk+-3.0) -o libpad-longpress.so pad-longpress.c -lm -Wl,--unresolved-symbols=ignore-all -Wl,-soname,libpad-longpress.so

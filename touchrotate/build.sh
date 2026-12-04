#!/bin/sh
# Builds touchrotate as a static, libc-free 32-bit ARM binary. Needs only clang and lld.
set -e
cd "$(dirname "$0")"
clang --target=armv7a-linux-eabi -march=armv7-a -marm -mfloat-abi=soft -O2 \
  -ffreestanding -fno-builtin -fno-stack-protector -nostdlib -static \
  -fuse-ld=lld -Wl,-e,_start -Wall -o touchrotate touchrotate.c

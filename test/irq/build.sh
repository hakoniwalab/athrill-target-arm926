#!/bin/sh
set -eu
cd "$(dirname "$0")"
docker run --pull never --rm -v "$PWD:/work" -w /work athrill-armv8a-toolchain32 sh -eu -c '
  arm-linux-gnueabihf-gcc -march=armv5te -marm -mfloat-abi=soft -ffreestanding \
    -fno-stack-protector -fno-pie -O2 -Wall -Wextra -nostdlib -static \
    -Wl,--build-id=none -Wl,-z,noexecstack -T link.ld -o irq.elf irq.S irq.c
'

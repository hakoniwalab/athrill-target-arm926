#!/bin/sh
set -eu
cd "$(dirname "$0")"
docker run --pull never --rm -v "$PWD:/work" -w /work athrill-armv8a-toolchain32 sh -eu -c '
  arm-linux-gnueabihf-gcc -march=armv5te -marm -mfloat-abi=soft -ffreestanding \
    -fno-delete-null-pointer-checks -fno-stack-protector -fno-pie -O2 -Wall -Wextra \
    -nostdlib -static -Wl,--build-id=none -Wl,-z,noexecstack -T link.ld -o system.elf system.S system.c
  timeout 60 qemu-system-arm -M versatilepb,audiodev=none -audiodev none,id=none -cpu arm926 \
    -kernel system.elf -display none -serial file:/tmp/system.out -monitor none -nic none &
  qemu=$!
  while kill -0 "$qemu" 2>/dev/null && ! tail -c 8 /tmp/system.out 2>/dev/null | grep -q "^end"; do
    sleep 0.05
  done
  kill "$qemu" 2>/dev/null || true
  wait "$qemu" 2>/dev/null || true
  tr -d "\r" < /tmp/system.out > /tmp/system.qemu
  test "$(tail -n 1 /tmp/system.qemu)" = end
  ! grep "^!" /tmp/system.qemu
  cp /tmp/system.qemu system.expected
'

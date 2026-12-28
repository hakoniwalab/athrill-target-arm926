#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
if [ -n "${ATHRILL_INSTRUCTIONS_JSON:-}" ]; then
  python3 -B tools/generate_aarch32.py --check --common "${ATHRILL_ARM_COMMON_DIR:-../athrill-arm-common}" "$ATHRILL_INSTRUCTIONS_JSON"
fi
docker run --pull never --rm -v "$PWD/test/insn:/work" -w /work athrill-armv8a-toolchain32 sh -eu -c '
  arm-linux-gnueabihf-gcc -march=armv5te -marm -mfloat-abi=soft -nostdlib -static \
    -Wl,--build-id=none -T link.ld -o insn.elf insn.S
  timeout 60 qemu-system-arm -M versatilepb -cpu arm926 -kernel insn.elf \
    -display none -serial file:/tmp/insn.out -monitor none -nic none &
  qemu=$!
  while kill -0 "$qemu" 2>/dev/null && ! tail -c 8 /tmp/insn.out 2>/dev/null | grep -q "^end"; do
    sleep 0.05
  done
  kill "$qemu" 2>/dev/null || true
  wait "$qemu" 2>/dev/null || true
  tr -d "\r" < /tmp/insn.out > /tmp/insn.qemu
  test "$(tail -n 1 /tmp/insn.qemu)" = end
  test "$(wc -l < /tmp/insn.qemu)" -eq "$(($(grep -c "^CASE(" insn_cases.inc) + 1))"
  cp /tmp/insn.qemu insn.expected
'

#!/bin/sh
set -eu
athrill="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
dir="$(cd "$(dirname "$0")" && pwd)/$2"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
cd "$work"
cp "$dir/device.txt" "$dir/board.dtb" .
# The guest spins after end. Athrill reports the clock limit with status 1.
status=0
"$athrill" -c1 -m "$dir/memory.txt" -d device.txt -t 30000000 "$dir/$2.elf" > output || status=$?
if [ "$status" -ne 0 ] && ! grep -q '^EXIT for timeout(' output; then
  tail -n 10 output
  exit "$status"
fi
sed '1,/^DEBUG_FUNC_FT_LOG_SIZE/d' output | sed '/^end$/q' > actual
test "$(tail -n 1 actual)" = end
diff -u "$dir/$2.expected" actual
echo "$2: $(wc -l < actual) lines as QEMU"

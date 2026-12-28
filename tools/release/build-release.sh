#!/bin/sh
# Builds the release archive for macOS on Apple silicon from the commits of versions.txt:
#   tools/release/build-release.sh <workspace>
# <workspace> holds athrill-target-arm926 (this checkout, at the release tag),
# and next to it athrill, athrill-arm-common, athrill-device and libyaml. The
# script checks each one out at its versions.txt commit (cloning it if it is
# missing), builds athrill3, runs CTest, and writes
# <workspace>/dist/athrill3-arm926-<release>-macos-arm64.tar.gz and its .sha256.
# The archive has the programs in bin/ with the names of tools/hako.py, the EV3
# board, a first program, README.txt, BUILD-INFO.txt and the licences.
# Needs: cmake, git, Python 3, and a C/C++ compiler.
set -eu
[ $# -eq 1 ] || { sed -n 2,11p "$0" >&2; exit 2; }
W=$(cd "$1" && pwd)
T=$W/athrill-target-arm926
[ -f "$T/versions.txt" ] || { echo "no $T/versions.txt" >&2; exit 1; }
v() { awk -v k="$1" '$1 == k { print $2 }' "$T/versions.txt"; }
REL=$(v athrill-target-arm926)
# athrill3 without options prints the version of target_cpu.h
grep -q "ATHRILL_TARGET_VERSION \"${REL#v}\"" "$T/src/cpu/target_cpu.h" || {
	echo "src/cpu/target_cpu.h does not have the version of versions.txt, $REL" >&2; exit 1; }
[ "$(uname -s)-$(uname -m)" = Darwin-arm64 ] || { echo "unsupported host $(uname -s)-$(uname -m)" >&2; exit 1; }

checkout() {	# <dir> <url> <commit>
	[ -d "$W/$1" ] || git clone -q "$2" "$W/$1"
	git -C "$W/$1" fetch -q origin
	git -C "$W/$1" checkout -q --detach "$3"
}
checkout athrill https://github.com/toppers/athrill.git "$(v athrill)"
checkout athrill-arm-common https://github.com/hakoniwalab/athrill-arm-common.git "$(v athrill-arm-common)"
checkout athrill-device https://github.com/hakoniwalab/athrill-device.git "$(v athrill-device)"
checkout libyaml https://github.com/yaml/libyaml.git "$(v libyaml)"

B=$T/build-release-macos-arm64
rm -rf "$B"
cd "$T"	# relative paths, so that BUILD-INFO.txt does not show this machine's
OPTIONS="-DCMAKE_BUILD_TYPE=Release -DATHRILL_DEVICE_YAML_SOURCE_DIR=../libyaml -DATHRILL_DEVICE_BINDINGS_DIR:STRING=bindings -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0"
# The program must not hold this machine's paths
export CFLAGS="-ffile-prefix-map=$W/=" CXXFLAGS="-ffile-prefix-map=$W/="
# shellcheck disable=SC2086
cmake -S . -B "$B" $OPTIONS
# without a number make starts everything at once, and the memory can run out
cmake --build "$B" --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-$(sysctl -n hw.ncpu)}"
# The release needs every test: ctest's exit status decides (a "99% tests passed" line is a failure).
if ! (cd "$B" && ctest --output-on-failure > ctest.log 2>&1); then
	grep -A20 'tests failed' "$B/ctest.log" >&2 || tail -40 "$B/ctest.log" >&2
	echo "ctest failed: no archive ($B/ctest.log)" >&2
	exit 1
fi
TESTS=$(grep 'tests passed' "$B/ctest.log")

if grep -aqF "$W" "$B/athrill3"; then
	echo "$B/athrill3 holds the path $W" >&2
	exit 1
fi

NAME=athrill3-arm926-$REL-macos-arm64
P=$W/dist/$NAME
rm -rf "$P" "$P.tar.gz" "$P.tar.gz.sha256"
mkdir -p "$P/bin"
cp "$B/athrill3" "$P/bin/athrill3-arm926"
cp "$T/tools/boot.py" "$P/bin/athrill3-arm926-boot"
chmod 755 "$P/bin/athrill3-arm926-boot"
cp "$T/test/hello/hello.elf" "$T/test/irq/memory.txt" "$T/test/irq/device.txt" "$P/"
cp "$W/athrill-device/boards/lego-ev3/ev3.dtb" "$T/tools/release/README.txt" "$P/"
cp "$T/LICENSE" "$P/LICENSE"
# A missing notice stops the release here.
python3 "$T/tools/release/notices.py" "$W" "$P" 'LICENSE.{}' "libyaml=$W/libyaml/License"
rev() { git -C "$W/$1" rev-parse HEAD; }
{
	echo "athrill3 (ARM926EJ-S) for macOS on Apple silicon (arm64), macOS 14 or later"
	echo "athrill-target-arm926 $(rev athrill-target-arm926) $REL"
	echo "athrill (core)        $(rev athrill)"
	echo "athrill-arm-common    $(rev athrill-arm-common)"
	echo "athrill-device        $(rev athrill-device) (the devices, ev3.dtb)"
	echo "libyaml               $(rev libyaml) (linked statically)"
	echo "compiler              $(cc --version | head -1)"
	echo "build                 cmake -S . -B build $OPTIONS"
	echo "tests                 ctest: $TESTS"
} > "$P/BUILD-INFO.txt"
# without the name of this machine's user
(cd "$W/dist" && python3 - "$NAME" << 'EOF'
import sys, tarfile
def plain(item):
    item.uid = item.gid = 0
    item.uname = item.gname = ""
    return item
with tarfile.open(sys.argv[1] + ".tar.gz", "w:gz") as tar:
    tar.add(sys.argv[1], filter=plain)
EOF
shasum -a 256 "$NAME.tar.gz" > "$NAME.tar.gz.sha256"
)
cat "$P/BUILD-INFO.txt"
echo "$W/dist/$NAME.tar.gz"

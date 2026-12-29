# athrill-target-arm926

This Athrill target runs A32 code for one ARM926EJ-S on a 32-bit bus.
It starts in Supervisor mode with IRQ and FIQ masked. Each instruction
takes one clock. A batch ends at a device access, a halt or the clock limit.
With `DEBUG_FUNC_ENABLE_SKIP_CLOCK 1`, a device can declare a read stable
until the next event. A short polling loop that repeats its registers and
flags can then advance by whole iterations within the current batch.
The target also uses device tick deadlines and treats a branch to itself
as an interruptible halt. Set `DEVICE_CONFIG_DEVICE_TICK_SKIP 0` or
`DEVICE_CONFIG_SPIN_HALT 0` to turn off the respective optimization.
The optional `-DARM926_TRACE=ON` test build reports a hash of MMIO writes
and interrupt entries, elapsed clocks and clocks skipped in polling loops.

The decoder caches instructions by 4 KiB page and checks the memory word
on every fetch, including when a program rewrites its own code.

## What runs

EV3RT programs, which use the TOPPERS/HRP3 kernel, run unmodified, and the
memory protection by the MMU works. EV3RT is not included here. You build it
yourself.

## Download

[The release](https://github.com/hakoniwalab/athrill-target-arm926/releases)
has the programs for macOS 14 or later on Apple silicon. On Linux,
[build from source](#build). There is nothing for Windows in this release.
In an empty directory

```sh
NAME=athrill3-arm926-v0.1.0-macos-arm64
URL=https://github.com/hakoniwalab/athrill-target-arm926/releases/download/v0.1.0
curl -LO "$URL/$NAME.tar.gz"
curl -LO "$URL/$NAME.tar.gz.sha256"
shasum -a 256 -c "$NAME.tar.gz.sha256"
tar xzf "$NAME.tar.gz"
cd "$NAME"
bin/athrill3-arm926 -c1 -m memory.txt -d device.txt -t 3000000 hello.elf
```

The program prints `Hello from ARM926 on Athrill`. `-t` is a limit in clocks.
The run ends there with exit status 1. To start your own uImage or ELF file,
use the boot tool, which needs Python 3

```sh
bin/athrill3-arm926-boot bin/athrill3-arm926 -m memory.txt -d device.txt -t 300000000 uImage
```

`BUILD-INFO.txt` has the commits and options of the build. The licences are in
`LICENSE` and `LICENSE.*`.

The program from the `curl` commands above starts directly. **If you download
the archive with a browser, macOS Gatekeeper may block `athrill3-arm926`.**
After the first launch attempt, open **System Settings > Privacy & Security**
and choose **Open Anyway** for the blocked program. You can also
[build from source](#build).
[Apple's Gatekeeper instructions](https://support.apple.com/en-us/102445)

## Build

Place `athrill`, `athrill-arm-common` and `athrill-device` next to this
checkout. CMake builds `athrill3` from the checked-in decoder and executors.
The host needs a C11 compiler, a C++ compiler and the Athrill core's build
dependencies.

```sh
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

`versions.txt` has the commits of the other repositories that `main` builds
from. The CI builds and tests with them on Ubuntu 24.04 and macOS 15.

## Business Pack build

The `athrill-arm926-build` recipe uses `tools/hako.py` on macOS and Linux.
For a standalone build, put a libyaml source checkout beside the other
three dependencies. The four `*_ROOT` environment variables corresponding
to the paths in `hakoniwa-build.yaml` override those paths.

```sh
python3 tools/hako.py doctor
python3 tools/hako.py build
python3 tools/hako.py test
python3 tools/hako.py install --install-dir ../install
test/hello/build.sh
python3 tools/hako.py smoke --install-dir ../install
```

The smoke test uses the EV3 board from athrill-device. It checks for one
line on UART1 and the clock limit. The guest build uses the same local
Docker image as `test/irq/build.sh`. The install includes the emulator,
the boot tool and a Component Receipt in `share/hakoniwa/receipts`.
Set `features.multi_instance` to true to run several machines. With
`features.cpu_module` also true, the build installs `lib/athrill-cpu-arm926.so`.
With `features.robot_runtime` true the build finds the Hakoniwa Robot Runtime
in `--install-dir` and installs `lib/athrill_ev3.so` there. This plugin connects
the EV3 board to a robot. Its settings are in the README of athrill-device's
`boards/lego-ev3`.

### Start your own uImage

From this checkout, set `prefix` to the install directory. For a recipe
build, use `work/recipes/athrill-arm926-build/install` under the Business
Pack root. Use an absolute path for the image if it is elsewhere.

```sh
prefix=../install
board="${ATHRILL_DEVICE_ROOT:-../athrill-device}/boards/lego-ev3/ev3.dtb"
cp "$board" ev3.dtb
"$prefix/bin/athrill3-arm926-boot" "$prefix/bin/athrill3-arm926" \
  -m test/irq/memory.txt -d test/irq/device.txt -t 300000000 uImage
```

`python3 tools/hako.py smoke --image uImage` does the same three times and
fails if the console or the LCD pictures differ. Add `--sdcard card.img` for
a card and `--buttons 3500:centre:down,3650:centre:up` to press a button at
a simulated time in milliseconds.

To see the LCD, add `DEVICE_CONFIG_SCREEN_VNC_PORT 5900` to the device file
and open `127.0.0.1:5900` in a VNC viewer. The arrows, Enter and Esc are the
buttons. `DEBUG_FUNC_REAL_TIME 1` keeps the run from getting ahead of real time.

The first argument to the boot tool selects the emulator. The device
file looks for `ev3.dtb` in the current directory. See
[AM1808 board and kernel images](#am1808-board-and-kernel-images) for
the image format, RAM ranges and boot registers.

For regeneration, set `ATHRILL_INSTRUCTIONS_JSON` to the absolute path of
the AARCHMRS `Instructions.json` used by the armv8a target. The wrapper
uses `rules_armv5te.py` in arm-common. The source hash and the Arm licence
notice are part of the generated files.

```sh
python3 -B tools/generate_aarch32.py "$ATHRILL_INSTRUCTIONS_JSON"
python3 -B tools/generate_aarch32.py --check "$ATHRILL_INSTRUCTIONS_JSON"
```

To include the freshness check in CTest, pass
`-DATHRILL_INSTRUCTIONS_JSON="$ATHRILL_INSTRUCTIONS_JSON"` when configuring.

## Save and go on later

`athrill3 --machine` can save the whole EV3 board while a program runs, and start from there any number of times.
**This works only for the EV3 board for now, and the file format can change.** From a build with
`-DATHRILL_ENABLE_MULTI_INSTANCE=ON`:

```sh
mkdir ../work
cp ../athrill-device/boards/lego-ev3/ev3.dtb test/irq/irq.elf test/irq/memory.txt test/irq/device.txt ../work
cd ../work
athrill3=../athrill-target-arm926/build/athrill3
```

Save at 60 µs, and at 500 µs to compare. Then go on from 60 µs, save at 500 µs again and compare. The last
command prints `same`.

```sh
$athrill3 --max-delay-usec 10 --save 60us:ready --save 500us:first \
  --machine -c1 -m memory.txt -d device.txt -t 300000 irq.elf
$athrill3 --max-delay-usec 10 --restore ready --save 500us:second \
  --machine -c1 -m memory.txt -d device.txt -t 300000 irq.elf
diff -r first second && echo same
```

The program has to be an ELF file: the boot tool for uImages does not pass these options on. A snapshot holds the
memory and the changes to the SD card, so look at what is in it before you give it away.
[Snapshots](https://github.com/toppers/athrill/blob/master/docs/snapshot.md) in Athrill has all options.

## Instruction comparison

`test/insn/build.sh` uses the local `athrill-armv8a-toolchain32` Docker
image to build the ELF at 0x10000 and capture the serial output of QEMU's
VersatilePB. It produces `test/insn/insn.elf` and `test/insn/insn.expected`.
Run the comparison after those files are available.

```sh
test/insn/build.sh
ctest --test-dir build --output-on-failure
```

The guest writes one line per case in hexadecimal. The fields are the case
number, R0 through R3, NZCVQ and, for stores, a checksum of the 128-byte
scratch area. It prints `end` and spins until the clock limit. The unit test
covers the PC, banked registers, alignment, exception returns, undefined
encodings and stops that cannot be part of this continuous run.

`test/insn/memory.txt` maps RAM at zero. `device.txt` selects the board
through `DEVICE_CONFIG_DEVICE_TREE`. The included `board.dtb` describes
the PL011 at 0x101f1000. To rebuild it from the source in that directory,
run `dtc -I dts -O dtb -o board.dtb board.dts`.

## System tests and several machines

The system guest covers modes, exceptions, CP15 and the page tables. It uses
the board of the instruction test, checks its own results and is compared with
the committed `test/system/system.expected` from QEMU's `versatilepb`.
`test/system/build.sh` builds the guest and records it again in Docker. A line
starting with `!` counts failed checks. Each other line begins with a
hexadecimal case number. The benchmark needs `arm-none-eabi-gcc`, or a
compatible compiler selected by `CC_ARM`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DATHRILL_ENABLE_MULTI_INSTANCE=ON -DATHRILL_BUILD_CPU_MODULE=ON
cmake --build build -j
ctest --test-dir build --output-on-failure
python3 test/system/benchmark.py build/athrill3
```

With `-DATHRILL_ENABLE_MULTI_INSTANCE=ON`, `athrill3 --machine <options>
--machine <options>` runs two machines in one process. For the CPU module,
put `--cpu build/athrill-cpu-arm926.so` after each `--machine`.
The machines tests compare the instruction, system, interrupt and
`test/hello` console records with separate runs. With `-DARM926_TRACE=ON`
they also compare each machine's trace. The benchmark runs 100 million
clocks three times with the MMU on, including process startup in elapsed time.

## Device plugins

In the device file, add `DEVICE_CONFIG_DEVICE_PLUGIN_<n> <compatible>=<path>`
from 0 without a gap, up to eight entries. Write the compatible's comma as
`%2C` because Athrill's configuration uses commas. For example

```text
DEVICE_CONFIG_DEVICE_PLUGIN_0 hakoniwa%2Csensor-device=/path/to/athrill_hakoniwa_sensor.so
```

The models can read the device file's strings and decimal numbers through
`host_value`. `ATHRILL_MACHINE_INDEX` starts at 0. `ATHRILL_MACHINE_INDEPENDENT`
is 1 for a machine started with `--machine` and 0 for a process.
`ATHRILL_MACHINE_STOP_REQUESTED` is 1 when the machine has been asked to stop.
For several machines the library must export
`athrill_device_plugin_multi_instance_v1` with value 1.

## ARMv5 system behavior

The CPU handles banked registers, exception entry and return, CP15, short
descriptors and separate instruction and data TLBs. Each TLB has 256 direct
mapped 1 KiB entries with separate read, write and execute tags for User and
privileged accesses. An address invalidate covers the original mapping.
After changing a descriptor or TTBR, software must invalidate the TLB.
Changes to SCTLR and DACR invalidate both TLBs. Fetch checks the word in
memory on every instruction, including after a remap.

Interrupt specifiers 0 and 1 on the CPU node are IRQ and FIQ. The polled VersatilePB
board uses a structural interrupt parent. With `DEBUG_FUNC_ENABLE_SKIP_CLOCK 1`,
the CPU can skip the two-instruction `msr cpsr_c, #value` and branch loop.
The next instruction at an event depends on the parity of elapsed clocks.

The interpreter is little-endian. Thumb entry and a nonzero FCSE PID stop
execution with a diagnostic. BXJ uses BX semantics. The cache maintenance
operations complete immediately. Jazelle, VFP, NEON and a JIT are outside
this stage.

## AM1808 board and kernel images

The EV3 board uses `boards/lego-ev3/ev3.dtb` from athrill-device. The
target maps the `ti,cp-intc` window from the tree and keeps an AINTC per
machine. Device lines and controller register accesses update IRQ and FIQ.
The CPU samples those signals at instruction boundaries.

Use `test/irq/memory.txt` for the three RAM regions and `test/irq/device.txt`
for the 300 MHz clock, clock skipping and the board file. Put `ev3.dtb` in
the working directory or change `DEVICE_CONFIG_DEVICE_TREE` to its path.
For a legacy uImage or a raw kernel, the boot tool builds a temporary ARM
ELF with one load segment and a start symbol. It passes ELF files through
to Athrill. For example, from this checkout

```sh
python3 tools/boot.py build/athrill3 -m test/irq/memory.txt -d test/irq/device.txt -t 300000000 uImage
python3 tools/boot.py build/athrill3 -m test/irq/memory.txt -d test/irq/device.txt -t 300000000 --load-address 0xc0008000 kernel.bin
```

The uImage must contain an uncompressed ARM kernel with valid header and
data CRC32s. The complete load range must fit in a single RAM region and
the entry must point to an aligned ARM instruction within the image.
For raw files the load address is also the entry.

The CPU starts in SVC mode with IRQ and FIQ masked, MMU and caches off
and r0 zero. Set `DEVICE_CONFIG_ARM926_MACHINE_NUMBER` for r1 and
`DEVICE_CONFIG_ARM926_PARAMETERS_ADDRESS` for r2 in the device file.
Both default to zero and accept decimal or hexadecimal values.

`test/irq/build.sh` builds the interrupt guest `test/irq/irq.elf` in Docker.
CTest compares the guest's UART1 record across all three image
formats with clock skipping on and off. The machines tests also run two
copies of the guest together. To run the interrupt and image checks directly

```sh
python3 test/irq/boot.py build/athrill3 test/irq/irq.elf ../athrill-device/boards/lego-ev3/ev3.dtb
```

The profile uses PC + 8 for operands and PC + 12 for STR and STM, measured
from the current instruction address. With alignment checks off, word loads
rotate and stores discard the low address bits. Halfwords align down to two
bytes and multiple and doubleword transfers align down to four bytes.
With SCTLR.A set, misaligned accesses take a data abort.

The EV3 board is compatible with LEGO(R) MINDSTORMS(R) EV3. LEGO is a trademark
of the LEGO Group, which does not sponsor this.

MIT licence. See [LICENSE](LICENSE) and the Arm notices in generated files.

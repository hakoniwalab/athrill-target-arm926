# athrill-target-arm926

This Athrill target runs A32 code for one ARM926EJ-S on a 32-bit bus.
It starts in Supervisor mode with IRQ and FIQ masked. Each instruction
takes one clock. A batch ends at a device access or the clock limit.
The decoder caches instructions by 4 KiB page and checks the memory word
on every fetch, including when a program rewrites its own code.

## Build

Place `athrill`, `athrill-arm-common` and `athrill-device` next to this
checkout. CMake builds `athrill3` from the checked-in decoder and executors.
The host needs a C11 compiler, a C++ compiler and the Athrill core's build
dependencies.

```sh
cmake -S . -B build
cmake --build build -j
ctest --test-dir build -R '^unit$' --output-on-failure
```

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

## Stage a1 limits

The interpreter uses little-endian flat memory. Thumb entry, SVC, BKPT,
undefined instructions and coprocessor accesses stop execution with a
diagnostic. BXJ uses BX semantics. The device layer supports polled serial
I/O. Interrupt delivery, exception entry, CP15, the MMU, caches, Jazelle,
VFP, NEON, the EV3 peripherals and a JIT are outside this stage.

The profile uses PC + 8 for operands and PC + 12 for STR and STM, measured
from the current instruction address. With alignment checks off, word loads
rotate and stores discard the low address bits. Halfwords align down to two
bytes and multiple and doubleword transfers align down to four bytes.
The SCTLR alignment bit is available in core state for the next stage.

MIT licence. See [LICENSE](LICENSE) and the Arm notices in generated files.

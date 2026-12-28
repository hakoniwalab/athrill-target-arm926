"""Measure the interpreter with MMU enabled and one load, store and call per loop."""
import os
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
CLOCKS = 100_000_000


def main():
    athrill = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        image = work / "loop.elf"
        subprocess.run([os.environ.get("CC_ARM", "arm-none-eabi-gcc"), "-march=armv5te",
                        "-marm", "-nostdlib", "-static", "-Wl,--build-id=none",
                        "-T", HERE / "link.ld", "-o", image, HERE / "loop.S"], check=True)
        (work / "device.txt").write_text("DEBUG_FUNC_ENABLE_SKIP_CLOCK 0\n")
        command = [athrill, "-c1", "-m", HERE.parent / "insn/memory.txt",
                   "-d", "device.txt", "-t", str(CLOCKS), image]
        speeds = []
        for _ in range(3):
            start = time.perf_counter()
            result = subprocess.run(command, cwd=work, capture_output=True, timeout=60)
            elapsed = time.perf_counter() - start
            if result.returncode != 1 or f"EXIT for timeout({CLOCKS}).".encode() not in result.stdout:
                raise SystemExit(result.stderr.decode(errors="replace"))
            speeds.append(CLOCKS / elapsed / 1e6)
            print(f"{elapsed:.3f} s, {speeds[-1]:.2f} MIPS")
        print(f"Median {statistics.median(speeds):.2f} MIPS")


if __name__ == "__main__":
    main()

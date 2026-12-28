"""Compare two concurrent machines with the same guests run separately."""
import argparse
from pathlib import Path
import subprocess
import tempfile

TEST = Path(__file__).resolve().parent


def run(athrill, work, guests, module=None, board="insn"):
    command = [str(athrill)]
    consoles = []
    for number, (image, clocks) in enumerate(guests):
        console = work / f"console-{number}"
        command += ["--machine"]
        if module:
            command += ["--cpu", str(module)]
        command += ["-c1", "-m", str(TEST / board / "memory.txt"),
                    "-d", str(TEST / board / "device.txt"), "-t", str(clocks),
                    "--console-log", str(console), "--log", str(work / f"log-{number}"),
                    str(image)]
        consoles.append(console)
    process = subprocess.run(command, cwd=work, capture_output=True, timeout=90)
    if process.returncode:
        raise SystemExit(process.stderr.decode(errors="replace")[-2000:])
    records = [console.read_bytes() for console in consoles]
    if any(not record.endswith(b"end\n") for record in records):
        raise SystemExit("Guest failed to reach end")
    return records


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("athrill", type=Path)
    parser.add_argument("--module", type=Path)
    parser.add_argument("--irq", type=Path, nargs=2, metavar=("ELF", "BOARD"))
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        (work / "board.dtb").write_bytes((TEST / "insn/board.dtb").read_bytes())
        guests = [(TEST / "system/system.elf", 2_000_000), (TEST / "insn/insn.elf", 30_000_000)]
        reference = [run(args.athrill.resolve(), work, [guest])[0] for guest in guests]
        if reference != [(TEST / name).read_bytes() for name in ("system/system.expected", "insn/insn.expected")]:
            raise SystemExit("A record differs from QEMU")
        module = args.module.resolve() if args.module else None
        if run(args.athrill.resolve(), work, guests, module) != reference:
            raise SystemExit("Concurrent records differ from standalone runs")
        print(f"Two machines with {module.name if module else 'built-in CPU'} matched both records")
        if args.irq:
            elf, board = args.irq
            (work / "ev3.dtb").write_bytes(board.read_bytes())
            guest = (elf.resolve(), 100_000)
            reference = run(args.athrill.resolve(), work, [guest], board="irq")
            if b"!" in reference[0] or run(args.athrill.resolve(), work, [guest, guest], module, "irq") != reference * 2:
                raise SystemExit("Concurrent EV3 interrupt records differ or contain errors")
            print("Two EV3 machines matched the standalone interrupt record")


if __name__ == "__main__":
    main()

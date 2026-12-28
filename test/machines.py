"""Compare two concurrent machines with the same guests run separately."""
import argparse
from pathlib import Path
import subprocess
import tempfile

from plugins import MESSAGE, board_with_plugin, configuration

TEST = Path(__file__).resolve().parent


def run(athrill, work, guests, module=None, board="insn", configs=None):
    command = [str(athrill)]
    consoles = []
    for number, (image, clocks) in enumerate(guests):
        console = work / f"console-{number}"
        command += ["--machine"]
        if module:
            command += ["--cpu", str(module)]
        device = TEST / board / "device.txt"
        if board == "hello":
            device = TEST / "irq/device.txt"
        if configs:
            device = work / f"device-{number}.txt"
            device.write_text(configs[number])
        command += ["-c1", "-m", str(TEST / board / "memory.txt"),
                    "-d", str(device), "-t", str(clocks),
                    "--console-log", str(console), "--log", str(work / f"log-{number}"),
                    str(image)]
        consoles.append(console)
    process = subprocess.run(command, cwd=work, capture_output=True, timeout=90)
    if process.returncode:
        raise SystemExit((process.stdout + process.stderr).decode(errors="replace")[-2000:])
    records = [console.read_bytes() for console in consoles]
    if board != "hello" and any(not record.endswith(b"end\n") for record in records):
        raise SystemExit("Guest failed to reach end")
    traces = [line for line in process.stderr.splitlines() if line.startswith(b"TRACE ")]
    return records, sorted(traces)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("athrill", type=Path)
    parser.add_argument("--module", type=Path)
    parser.add_argument("--irq", type=Path, nargs=2, metavar=("ELF", "BOARD"))
    parser.add_argument("--plugin", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        (work / "board.dtb").write_bytes((TEST / "insn/board.dtb").read_bytes())
        guests = [(TEST / "system/system.elf", 2_000_000), (TEST / "insn/insn.elf", 30_000_000)]
        athrill = args.athrill.resolve()
        separate = [run(athrill, work, [guest]) for guest in guests]
        reference = [records[0] for records, _ in separate]
        if reference != [(TEST / name).read_bytes() for name in ("system/system.expected", "insn/insn.expected")]:
            raise SystemExit("A record differs from QEMU")
        module = args.module.resolve() if args.module else None
        traces = sorted(trace for _, lines in separate for trace in lines)
        if run(athrill, work, guests, module) != (reference, traces):
            raise SystemExit("Concurrent records differ from standalone runs")
        print(f"Two machines with {module.name if module else 'built-in CPU'} matched both records")
        if args.irq:
            elf, board = args.irq
            (work / "ev3.dtb").write_bytes(board.read_bytes())
            guest = (elf.resolve(), 100_000)
            reference, traces = run(athrill, work, [guest], board="irq")
            if b"!" in reference[0] or run(athrill, work, [guest, guest], module, "irq") != (reference * 2, traces * 2):
                raise SystemExit("Concurrent EV3 interrupt records differ or contain errors")
            print("Two EV3 machines matched the standalone interrupt record")
            hello = (TEST / "hello/hello.elf", 100_000)
            reference, traces = run(athrill, work, [hello], board="hello")
            expected = (reference * 2, traces * 2)
            if reference != [MESSAGE] or run(athrill, work, [hello, hello], module, "hello") != expected:
                raise SystemExit("Concurrent hello records differ from the standalone run")
            print("Two ARM926 machines matched the standalone hello record")
            if args.plugin:
                (work / "ev3.dtb").write_bytes(board_with_plugin(board))
                config = (TEST / "irq/device.txt").read_text()
                configs = [config + configuration(args.plugin.resolve(), i, 1) for i in range(2)]
                if run(athrill, work, [hello, hello], module, "hello", configs) != expected:
                    raise SystemExit("Hello records with plugins differ from the standalone run")
                print("Both plugins checked their machine's host values")


if __name__ == "__main__":
    main()

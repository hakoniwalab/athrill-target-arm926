"""Compare uninterrupted runs with fresh processes started at shared boundaries."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile


TEST = Path(__file__).resolve().parents[1]
ATHRILL = Path(sys.argv[1]).resolve()
EV3_BOARD = Path(sys.argv[2]).resolve()
INSN = TEST / "insn"
IRQ = TEST / "irq"


def run(work, guest, end, delay, saves=(), restore=None, refuse=False):
    board, clocks_per_us = (IRQ, 300) if guest == "irq" else (INSN, 100)
    console = work / "console"
    args = [str(ATHRILL), "--max-delay-usec", str(delay)]
    if restore:
        args += ["--restore", str(restore)]
    for time, directory in saves:
        args += ["--save", f"{time}us:{directory}"]
    args += ["--machine", "-c1", "-m", str(board / "memory.txt"),
             "-d", str(board / "device.txt"), "-t", str(end * clocks_per_us),
             "--console-log", str(console), "--log", str(work / "log"),
             str(TEST / guest / f"{guest}.elf")]
    result = subprocess.run(args, cwd=work, capture_output=True, timeout=55)
    if refuse:
        if result.returncode <= 0 or b"SHA-256" not in result.stderr:
            raise AssertionError(f"Changed file was not refused: {result.stderr!r}")
        return
    if result.returncode:
        raise AssertionError(f"{args}: {result.stderr[-2000:]!r}")
    return console.read_bytes()


def files(directory):
    return {path.relative_to(directory): path.read_bytes()
            for path in directory.rglob("*") if path.is_file()}


def compare(first, second):
    a, b = files(first), files(second)
    for name in sorted(a.keys() | b.keys()):
        if a.get(name) != b.get(name):
            raise AssertionError(f"{first} and {second} differ in {name}")


def spread(work, guest, starts, end, delay=100):
    # A restored interval ends at the next start. Its second save is inside it.
    saves = []
    for start in starts:
        saves += [(start, work / f"at-{start}"), (start + delay, work / f"next-{start}")]
    original = run(work, guest, end, delay, saves)
    # The program for the EV3 board checks itself.
    if b"!" in original if guest == "irq" else original != (TEST / guest / f"{guest}.expected").read_bytes():
        raise AssertionError(f"{guest}: uninterrupted console differs")
    prefix = run(work, guest, starts[0], delay)
    offset = len(prefix)
    if not original.startswith(prefix):
        raise AssertionError(f"{guest}: first interval differs")
    for start, limit in zip(starts, starts[1:] + [end]):
        snapshot = work / f"at-{start}"
        output = work / f"restored-{start}"
        record = run(work, guest, limit, delay, [(start + delay, output)], snapshot)
        compare(work / f"next-{start}", output)
        if original[offset:offset + len(record)] != record:
            raise AssertionError(f"{guest}: console differs after {start} us")
        offset += len(record)
    if offset != len(original):
        raise AssertionError(f"{guest}: incomplete restored console")


def consecutive(work):
    saves = [(i, work / f"at-{i}") for i in range(1, 22)]
    original = run(work, "insn", 22, 1, saves)
    for start in range(1, 21):
        output = work / f"restored-{start}"
        record = run(work, "insn", 22, 1, [(start + 1, output)], work / f"at-{start}")
        compare(work / f"at-{start + 1}", output)
        prefix = run(work, "insn", start, 1)
        if prefix + record != original:
            raise AssertionError(f"Console differs after {start} us")

    source = work / "at-1"
    before = files(source)
    expected = original[len(run(work, "insn", 1, 1)):]
    for i in range(10):
        output = work / f"repeat-{i}"
        record = run(work, "insn", 22, 1, [(21, output)], source)
        compare(work / "at-21", output)
        if record != expected:
            raise AssertionError(f"Console differs on restore {i}")
    if files(source) != before:
        raise AssertionError("Restore changed its source")
    manifest = json.loads((source / "snapshot.json").read_text())
    cpu = next(part for part in manifest["machines"][0]["parts"] if part["kind"] == "cpu")
    path = source / cpu["file"]
    data = bytearray(path.read_bytes())
    data[0] ^= 1
    path.write_bytes(data)
    run(work, "insn", 22, 1, restore=source, refuse=True)


def main():
    with tempfile.TemporaryDirectory() as directory:
        for name in ("insn", "system", "irq", "consecutive"):
            work = Path(directory) / name
            work.mkdir()
            (work / "board.dtb").write_bytes((INSN / "board.dtb").read_bytes())
            (work / "ev3.dtb").write_bytes(EV3_BOARD.read_bytes())
            if name == "insn":
                spread(work, name, list(range(1000, 300000, 10000)), 300000)
            elif name == "system":
                spread(work, name, list(range(1000, 20000, 2000)), 20000)
            elif name == "irq":
                spread(work, name, list(range(5, 335, 10)), 340, 5)
            else:
                consecutive(work)


if __name__ == "__main__":
    main()

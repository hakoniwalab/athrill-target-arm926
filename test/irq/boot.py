"""Compare the EV3 interrupt record for ELF, raw and legacy uImage boots."""
import argparse
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = Path(__file__).resolve().parent
BOOT = HERE.parents[1] / "tools/boot.py"


def binary(elf):
    # The guest is linked as one load segment. The linker may include ELF
    # headers before the first instruction in that segment.
    data = elf.read_bytes()
    entry, offset = struct.unpack_from("<II", data, 24)
    stride, count = struct.unpack_from("<HH", data, 42)
    segments = [struct.unpack_from("<8I", data, offset + i * stride) for i in range(count)]
    segment, = (segment for segment in segments if segment[0] == 1)
    _, start, _, address, size, _, _, _ = segment
    return entry, data[start + entry - address:start + size]


def uimage(data, load, entry, **changes):
    fields = dict(magic=0x27051956, size=len(data), crc=zlib.crc32(data), arch=2, kind=2, compression=0)
    fields.update(changes)
    header = struct.pack(">7I4B32s", fields["magic"], 0, 0, fields["size"], load, entry,
                         fields["crc"], 5, fields["arch"], fields["kind"], fields["compression"], b"irq")
    return header[:4] + struct.pack(">I", zlib.crc32(header)) + header[8:] + data


def run(command, work, image, *options, error=None):
    result = subprocess.run([*command, *options, image], cwd=work, capture_output=True, timeout=30)
    if error:
        if result.returncode != 2 or error.encode() not in result.stderr:
            raise SystemExit(f"Expected {error}: {result.stderr!r}")
        return
    _, marker, output = result.stdout.partition(b"DEBUG_FUNC_FT_LOG_SIZE=")
    _, _, output = output.partition(b"\n")
    record, limit, _ = output.partition(b"EXIT for timeout(100000).")
    if (result.returncode != 1 or not marker or not limit or not record.endswith(b"end\n")
            or b"!" in record or b"ARM926:" in result.stderr):
        raise SystemExit(f"Failed {image}: {record!r}\n{result.stderr.decode(errors='replace')}")
    return record


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("athrill", type=Path)
    parser.add_argument("elf", type=Path)
    parser.add_argument("board", type=Path)
    args = parser.parse_args()
    elf = args.elf.resolve()
    address, data = binary(elf)
    command = [sys.executable, "-B", BOOT, args.athrill.resolve(), "-m", HERE / "memory.txt",
               "-d", "device.txt", "-t", "100000"]
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        (work / "ev3.dtb").write_bytes(args.board.read_bytes())
        config = (HERE / "device.txt").read_text()
        raw = work / "raw.bin"
        raw.write_bytes(data)
        image = work / "uImage"
        valid = uimage(data, address, address)
        image.write_bytes(valid)
        reference = None
        for skip in (0, 1):
            (work / "device.txt").write_text(config.replace("SKIP_CLOCK 1", f"SKIP_CLOCK {skip}"))
            for record in (run(command, work, elf), run(command, work, raw, "--load-address", hex(address)),
                           run(command, work, image)):
                if reference is None:
                    reference = record
                if record != reference:
                    raise SystemExit(f"Different record with skip={skip}: {record!r}")
        print(reference.decode(), end="")
        (work / "device.txt").write_text(config + "DEVICE_CONFIG_ARM926_MACHINE_NUMBER 1234\n"
                                        "DEVICE_CONFIG_ARM926_PARAMETERS_ADDRESS 0xc0000100\n")
        image.write_bytes(uimage(bytes(4) + data, address - 4, address))
        record = run(command, work, image)
        if not reference.startswith(b"boot 00000000 00000000\n"):
            raise SystemExit(f"Wrong default boot registers: {reference!r}")
        if record != reference.replace(b"boot 00000000 00000000", b"boot 000004d2 c0000100"):
            raise SystemExit(f"Wrong boot registers or entry: {record!r}")
        bad = [
            (valid[:63], "truncated"),
            (uimage(data, address, address, magic=0), "magic"),
            (valid[:4] + bytes(4) + valid[8:], "header CRC32"),
            (valid[:-1] + bytes([valid[-1] ^ 1]), "data CRC32"),
            (uimage(data, address, address, size=len(data) + 1), "size"),
            (valid + b"extra", "size"),
            (uimage(data, address, address, compression=1), "compression"),
            (uimage(data, address, address, arch=1), "ARM kernel"),
            (uimage(data, address, address, kind=1), "ARM kernel"),
            (uimage(data, 0x01c20000, 0x01c20000), "outside RAM"),
            (uimage(data, 0xc3fffffc, 0xc3fffffc), "outside RAM"),
            (uimage(data, address, address - 4), "entry address"),
        ]
        for invalid, error in bad:
            image.write_bytes(invalid)
            run(command, work, image, error=error)
        run(command, work, raw, "--load-address", "0xfffffffc", error="load address")
        print("ELF, raw and uImage matched with and without clock skipping")
        print(f"Boot registers and entry verified, {len(bad) + 1} invalid images rejected")


if __name__ == "__main__":
    main()

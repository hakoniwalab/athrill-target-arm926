#!/usr/bin/env python3
"""Load an ARM926 kernel through Athrill's normal ELF loader."""
import argparse
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib


HEADER = struct.Struct(">7I4B32s")
MAGIC = 0x27051956


def uimage(image):
    if len(image) < HEADER.size:
        raise ValueError("truncated uImage header")
    magic, crc, _, size, load, entry, data_crc, _, arch, kind, compression, _ = HEADER.unpack_from(image)
    if magic != MAGIC:
        raise ValueError("invalid uImage magic")
    header = bytearray(image[:HEADER.size])
    header[4:8] = bytes(4)
    if zlib.crc32(header) != crc:
        raise ValueError("uImage header CRC32 mismatch")
    if arch != 2 or kind != 2:
        raise ValueError("uImage must contain an ARM kernel")
    if compression != 0:
        raise ValueError("unsupported uImage compression")
    data = image[HEADER.size:]
    if not size or len(data) != size:
        raise ValueError("uImage data size mismatch")
    if zlib.crc32(data) != data_crc:
        raise ValueError("uImage data CRC32 mismatch")
    return load, entry, data


def check_ram(memory, load, entry, size):
    if not size or load < 0 or load + size > 1 << 32:
        raise ValueError("invalid image size or load address")
    if entry % 4 or not load <= entry <= load + size - 4:
        raise ValueError("entry address must identify an ARM instruction within the image")
    for line in memory.read_text().splitlines():
        fields = line.replace(",", " ").split()
        if not fields or fields[0] != "RAM":
            continue
        if len(fields) not in (3, 4):
            raise ValueError(f"invalid RAM definition in {memory}")
        start = int(fields[1], 16)
        end = start + int(fields[2]) * 1024
        if 0 <= start <= load and load + size <= end <= 1 << 32:
            return
    raise ValueError(f"load range at {load:#x} ({size} bytes) is outside RAM")


def elf(load, entry, data):
    # Like the ARMv8A boot tool, give Athrill one load segment and a start symbol.
    offset = 0x1000
    names = b"\0.text\0.symtab\0.strtab\0.shstrtab\0"
    symbols = bytes(16) + struct.pack("<IIIBBH", 1, entry, 0, 0x12, 0, 1)
    strings = b"\0start\0"
    symtab = (offset + len(data) + 3) & ~3
    strtab = symtab + len(symbols)
    shstrtab = strtab + len(strings)
    sections = (shstrtab + len(names) + 3) & ~3
    header = struct.pack("<16sHHIIIIIHHHHHH", b"\x7fELF\1\1\1", 2, 40, 1, entry, 52,
                         sections, 0x05000000, 52, 32, 1, 40, 5, 4)
    segment = struct.pack("<8I", 1, offset, load, load, len(data), len(data), 7, 1)
    table = bytes(40)
    table += struct.pack("<10I", names.index(b".text"), 1, 6, load, offset, len(data), 0, 0, 1, 0)
    table += struct.pack("<10I", names.index(b".symtab"), 2, 0, 0, symtab, len(symbols), 3, 1, 4, 16)
    table += struct.pack("<10I", names.index(b".strtab"), 3, 0, 0, strtab, len(strings), 0, 0, 1, 0)
    table += struct.pack("<10I", names.index(b".shstrtab"), 3, 0, 0, shstrtab, len(names), 0, 0, 1, 0)
    body = (header + segment).ljust(offset, b"\0") + data
    return (body.ljust(symtab, b"\0") + symbols + strings + names).ljust(sections, b"\0") + table


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("athrill", type=Path)
    parser.add_argument("-m", "--memory", type=Path, required=True)
    parser.add_argument("-d", "--device", type=Path, required=True)
    parser.add_argument("-t", "--clocks", type=int, required=True)
    parser.add_argument("--load-address", type=lambda value: int(value, 0),
                        help="load and entry address for a raw binary")
    parser.add_argument("image", type=Path)
    args = parser.parse_args()
    command = [args.athrill, "-c1", "-m", args.memory, "-d", args.device, "-t", str(args.clocks)]
    try:
        with args.image.open("rb") as source:
            if args.load_address is None and source.read(4) == b"\x7fELF":
                return subprocess.call([*command, args.image])
            source.seek(0)
            image = source.read()
        if args.load_address is None:
            load, entry, data = uimage(image)
        else:
            load = entry = args.load_address
            data = image
        check_ram(args.memory, load, entry, len(data))
        with tempfile.TemporaryDirectory() as directory:
            program = Path(directory) / "kernel.elf"
            program.write_bytes(elf(load, entry, data))
            return subprocess.call([*command, program])
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    raise SystemExit(main())

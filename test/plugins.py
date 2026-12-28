"""Load two device plugins and check the device tree diagnostics."""
from pathlib import Path
import subprocess
import sys
import tempfile

HELLO = Path(__file__).resolve().parent / "hello"
MESSAGE = b"Hello from ARM926 on Athrill\n"


def board_with_plugin(board):
    # Keep the DTB layout and the UART, changing only the first root compatible.
    return board.read_bytes().replace(b"lego,ev3\0", b"test,arm\0", 1)


def configuration(plugin, index, independent, number=0):
    return (f"DEVICE_CONFIG_DEVICE_PLUGIN_{number} test%2Carm={plugin}\n"
            f"HAKO_AIRCRAFT_INDEX {index}\n"
            f"TEST_INDEPENDENT {independent}\n"
            "DEVICE_CONFIG_RASPIMOUSE_MANIFEST mouse.json\n")


def main():
    athrill, board, sensor, plugin = (Path(arg).resolve() for arg in sys.argv[1:])
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        (work / "ev3.dtb").write_bytes(board_with_plugin(board))
        config = (HELLO.parent / "irq/device.txt").read_text()

        def run(lines):
            (work / "device.txt").write_text(config + lines)
            result = subprocess.run([athrill, "-c1", "-m", HELLO / "memory.txt", "-d", "device.txt",
                                     "-t", "100000", HELLO / "hello.elf"], cwd=work, capture_output=True, timeout=30)
            if result.returncode != 1:
                raise SystemExit(f"Unexpected status {result.returncode}: {result.stderr!r}")
            return result.stdout

        first = f"DEVICE_CONFIG_DEVICE_PLUGIN_0 hakoniwa%2Csensor-device={sensor}\n"
        second = configuration(plugin, 0, 0, 1)
        output = run(first + second + "DEVICE_CONFIG_DEVICE_PLUGIN_3 unused=missing.so\n")
        if MESSAGE + b"EXIT for timeout(100000)." not in output:
            raise SystemExit(f"Plugin board failed: {output!r}")

        prefix = b"ERROR: DEVICE_CONFIG_DEVICE_TREE: "
        for mapping in ("test%2Carm", "=missing.so", "test%2Carm="):
            output = run(f"DEVICE_CONFIG_DEVICE_PLUGIN_0 {mapping}\n")
            if prefix + b"DEVICE_CONFIG_DEVICE_PLUGIN_<n> needs <compatible>=<path of the library>" not in output:
                raise SystemExit(f"Wrong diagnostic for {mapping}: {output!r}")
        for lines in ("DEVICE_CONFIG_DEVICE_PLUGIN_0 test%2Carm=missing.so\n", first + first.replace("_0 ", "_1 ")):
            output = run(lines)
            if prefix + b"the board could not be built" not in output:
                raise SystemExit(f"Wrong board diagnostic: {output!r}")
        print("Two plugins, host values, a gap and invalid mappings checked")


if __name__ == "__main__":
    main()

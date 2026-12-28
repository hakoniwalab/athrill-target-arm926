#!/usr/bin/env python3
"""Generate the AArch32 decoders, executors and tests from AARCHMRS."""
import argparse
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("instructions", type=Path)
    parser.add_argument("--common", type=Path, default=ROOT.parent / "athrill-arm-common")
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    sys.path.insert(0, str(args.common / "tools"))
    from generate_aarch32 import generate_files
    import rules_armv5te

    generate_files(ROOT, rules_armv5te, args)


if __name__ == "__main__":
    main()

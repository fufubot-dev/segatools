#!/usr/bin/env python3

import sys
from pathlib import Path


def main() -> int:
    if len(sys.argv) != 4:
        print("usage: patch-pe-import-name.py <file> <old_name> <new_name>", file=sys.stderr)
        return 2

    target = Path(sys.argv[1])
    old_name = sys.argv[2].encode("ascii")
    new_name = sys.argv[3].encode("ascii")

    if len(old_name) != len(new_name):
        print("old and new import names must have identical length", file=sys.stderr)
        return 2

    data = bytearray(target.read_bytes())
    matches = []
    start = 0

    while True:
        idx = data.find(old_name, start)
        if idx < 0:
            break
        matches.append(idx)
        start = idx + len(old_name)

    if not matches:
        print(f"{target}: import name '{old_name.decode()}' not found", file=sys.stderr)
        return 1

    for idx in matches:
        data[idx:idx + len(old_name)] = new_name

    target.write_bytes(data)
    print(f"{target}: replaced {len(matches)} occurrence(s) of {old_name.decode()} with {new_name.decode()}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

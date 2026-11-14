#!/usr/bin/env python3
"""Write or verify the external CRC-32 index for every flat THD2 companion in a pack."""

import argparse
from pathlib import Path
import re
import sys
import zlib


NAME = "thd2.index"
HEADER = b"THD2INDEX 2 CRC32\n"
MAX_FILES = 1024
MAX_FILE_BYTES = 64 * 1024 * 1024
MAX_INDEX_BYTES = 384 * MAX_FILES


def filename_valid(name):
    return 4 < len(name) <= 255 and name.endswith(".hd2") and all(33 <= ord(char) <= 126 and char not in "/\\" for char in name)


def decode(data):
    if len(data) > MAX_INDEX_BYTES or not data.startswith(HEADER):
        raise ValueError("invalid THD2 integrity index header/size")
    entries, previous = {}, ""
    lines = data[len(HEADER):].splitlines(keepends=True)
    if len(lines) > MAX_FILES:
        raise ValueError("too many THD2 integrity entries")
    for line in lines:
        fields = line[:-1].split(b"\t") if line.endswith(b"\n") else []
        if len(fields) != 3 or not re.fullmatch(b"[0-9a-f]{8}", fields[0]) or not re.fullmatch(b"0|[1-9][0-9]{0,7}", fields[1]):
            raise ValueError("invalid THD2 integrity entry")
        try:
            name = fields[2].decode("ascii")
        except UnicodeDecodeError as error:
            raise ValueError("non-ASCII THD2 filename") from error
        size = int(fields[1])
        if not filename_valid(name) or name <= previous or size > MAX_FILE_BYTES:
            raise ValueError("invalid THD2 integrity filename/order/size")
        entries[name] = {"bytes": size, "crc32": fields[0].decode("ascii")}
        previous = name
    return entries


def checksum(file):
    value, size = 0, 0
    for block in iter(lambda: file.read(1024 * 1024), b""):
        value = zlib.crc32(block, value)
        size += len(block)
    return f"{value:08x}", size


def write(directory):
    directory = Path(directory)
    lines = [HEADER]
    for path in sorted(directory.glob("*.hd2")):
        if not path.is_file() or not filename_valid(path.name):
            raise ValueError(f"invalid companion filename: {path.name}")
        with path.open("rb") as file:
            crc32, size = checksum(file)
        lines.append(f"{crc32}\t{size}\t{path.name}\n".encode("ascii"))
    data = b"".join(lines)
    decode(data)
    temporary = directory / (NAME + ".tmp")
    temporary.write_bytes(data)
    temporary.replace(directory / NAME)
    return directory / NAME


def verify(directory):
    directory = Path(directory)
    entries = decode((directory / NAME).read_bytes())
    files = {path.name for path in directory.glob("*.hd2")}
    if files != set(entries):
        raise ValueError("THD2 integrity inventory mismatch")
    for name, expected in entries.items():
        with (directory / name).open("rb") as file:
            crc32, size = checksum(file)
        if size != expected["bytes"] or crc32 != expected["crc32"]:
            raise ValueError(f"THD2 integrity mismatch: {name}")
    return entries


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--check", action="store_true", help="verify the existing index without rewriting it")
    args = parser.parse_args()
    try:
        if not args.check:
            write(args.directory)
        entries = verify(args.directory)
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        return 1
    print(f"{NAME}: {len(entries)} companions, {sum(entry['bytes'] for entry in entries.values()):,} bytes verified")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

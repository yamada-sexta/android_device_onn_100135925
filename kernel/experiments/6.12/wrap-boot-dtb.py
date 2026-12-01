#!/usr/bin/env python3
"""Replace the one base FDT in the t402aa boot v2 Android DT table."""

import argparse
import struct
from pathlib import Path

DT_TABLE_MAGIC = 0xD7B7AB1E
FDT_MAGIC = 0xD00DFEED
HEADER = struct.Struct(">8I")
ENTRY = struct.Struct(">8I")
FDT_HEADER = struct.Struct(">2I")


def validate_fdt(data: bytes) -> None:
    if len(data) < 40 or FDT_HEADER.unpack_from(data) != (FDT_MAGIC, len(data)):
        raise ValueError("expected one complete raw FDT")


def replace_fdt(table: bytes, fdt: bytes) -> bytes:
    validate_fdt(fdt)
    magic, length, header_size, entry_size, count, entries_offset, page, version = (
        HEADER.unpack_from(table)
    )
    if (
        (magic, length) != (DT_TABLE_MAGIC, len(table))
        or (header_size, entries_offset) != (HEADER.size, HEADER.size)
        or entry_size != ENTRY.size
        or count != 1
        or version != 0
    ):
        raise ValueError("expected the reference boot v2 single-entry Android DT table")

    dt_size, dt_offset, *selection = ENTRY.unpack_from(table, entries_offset)
    if dt_offset != entries_offset + entry_size or dt_offset + dt_size != len(table):
        raise ValueError("unexpected reference DT table payload layout")
    validate_fdt(table[dt_offset:])

    header = HEADER.pack(
        magic, dt_offset + len(fdt), header_size, entry_size, count, entries_offset, page, version
    )
    return header + ENTRY.pack(len(fdt), dt_offset, *selection) + fdt


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference_table", type=Path)
    parser.add_argument("fdt", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.write_bytes(replace_fdt(args.reference_table.read_bytes(), args.fdt.read_bytes()))


if __name__ == "__main__":
    main()

#!/usr/bin/env python
"""Pack a binary that the firmware stores packed (SRCS_PACK in a target Makefile).

Output: the unpacked length as 4 bytes, little-endian, then the data as raw
deflate (RFC 1951, no zlib or gzip header). software/components/unpack.c
unpacks it.

Usage: pack_blob.py <input> <output>
"""
import struct
import sys
import zlib


def pack(data):
    packer = zlib.compressobj(9, zlib.DEFLATED, -15, 9)
    packed = packer.compress(data) + packer.flush()
    if zlib.decompress(packed, -15) != data:
        raise ValueError("packed data does not unpack to the input")
    return struct.pack("<I", len(data)) + packed


def main():
    if len(sys.argv) != 3:
        sys.stderr.write(__doc__)
        return 2
    with open(sys.argv[1], "rb") as f:
        data = f.read()
    with open(sys.argv[2], "wb") as f:
        f.write(pack(data))
    return 0


if __name__ == "__main__":
    sys.exit(main())

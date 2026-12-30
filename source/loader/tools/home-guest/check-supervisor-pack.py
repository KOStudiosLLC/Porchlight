#!/usr/bin/env python3
"""Fail before embedding a stale or incorrectly sized diagnostic supervisor."""
import pathlib
import struct
import sys


raw = pathlib.Path(sys.argv[1]).read_bytes()
packed = pathlib.Path(sys.argv[2]).read_bytes()
if len(raw) < 12 or len(raw) % 4 or struct.unpack_from("<I", raw, 8)[0] != len(raw):
    raise SystemExit("supervisor raw file/header size mismatch")
if len(packed) < 4 or packed[0] != 0x10 or int.from_bytes(packed[1:4], "little") != len(raw):
    raise SystemExit("supervisor LZ10 header/raw size mismatch")

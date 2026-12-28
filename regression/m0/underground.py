"""Run M1.1 in separate game processes and check malformed URAI records."""

import struct
import subprocess
import sys
import tempfile
from pathlib import Path


def run(probe, *args):
    subprocess.run([probe, *args], check=True)


def check(probe, classic, directory):
    before = directory / "before.sav"
    after = directory / "after.sav"
    broken = directory / "broken.sav"
    run(probe, "m11-create", before, after, directory / "extended.sav")
    run(probe, "m11-check", after, classic)

    data = after.read_bytes()
    if b"URAI" in before.read_bytes() or data.count(b"URAI") != 1:
        raise RuntimeError("Unexpected underground chunk count")
    offset = data.index(b"URAI") + 4
    # Length, version, next ID, count, then two records of five words each.
    length = struct.unpack_from(">I", data, offset)[0]
    chunk = data[offset - 4 : offset + 4 + length]
    broken.write_bytes(data[: offset - 4] + chunk + data[offset - 4 :])
    run(probe, "m11-reject", broken)
    for field, value in [
        (0, 8),  # short header
        (1, 3),  # unknown version
        (2, 2),  # next ID already in use
        (3, 0xFFFFFFFF),  # invalid count
        (4, 0),  # reserved ID
        (5, 0xFFFFFFFF),  # outside map
        (6, 34 * 64 + 44),  # invalid geometry
        (7, 0),  # surface height
        (8, 256),  # owner does not fit in one byte
        (8, 4),  # missing company
        (9, 1),  # duplicate ID
        (12, -24),  # insufficient vertical clearance
    ]:
        invalid = bytearray(data)
        struct.pack_into(">I", invalid, offset + 4 * field, value & 0xFFFFFFFF)
        broken.write_bytes(invalid)
        run(probe, "m11-reject", broken)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        check(sys.argv[1], sys.argv[2], Path(temp))

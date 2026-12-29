"""Check profiles, linked template versions and invalid references in separate processes."""

import struct
import subprocess
import sys
import tempfile
from pathlib import Path


def run(probe, *args):
    return subprocess.run(
        [probe, *args], check=True, stdout=subprocess.PIPE
    ).stdout.splitlines()


def check(probe, directory):
    base = directory / "after.sav"
    sample = directory / "design.sav"
    broken = directory / "invalid.sav"
    run(probe, "m11-create", directory / "before.sav", base)
    run(probe, "m6-surface", base, directory / "surface.sav")
    first = run(probe, "m6-create", base, sample)
    # The next process must load the placed versions without the local library.
    (directory / "design.sav.library").rename(directory / "backup.dat")
    second = run(probe, "m6-check", sample)
    if first[-1] != second[-1] or not first[-1].startswith(b"T21 "):
        raise RuntimeError("The installed geometry or price changed on reload")
    print(first[-2].decode(), first[-1].decode())
    data = sample.read_bytes()
    start = data.index(b"DSGN") + 8
    geo = data.index(b"GEO2") + 8

    def word(i):
        return struct.unpack_from(">I", data, start + i * 4)[0]

    pieces = 9 + word(8)
    if word(2) != 4 or word(pieces) != 8:
        raise RuntimeError("Missing designs or track references")
    for field, value in [
        (0, 0),
        (1, 1),
        (2, 257),
        (3, 0),
        (4, 255),
        (6, 0xFFFFFFFF),
        (8, 0xFFFFFFFF),
        (9, 0),
        (10, 0xFFFFFFFF),
        (11, 0x7FFFFFFF),
        (12, 8),
        (13, 9),
        (14, 0),
        (15, 2),
        (17, 1),
        (19, 25),
        (20, 33),
        (21, 513),
        (22, 33),
        (24, 2),
        (25, 0x7FFFFFFF),
        (pieces, 7),
        (pieces + 1, 0xFFFFFFFF),
        (pieces + 2, word(pieces + 1)),
    ]:
        invalid = bytearray(data)
        struct.pack_into(">I", invalid, start + 4 * field, value)
        broken.write_bytes(invalid)
        run(probe, "m11-reject", broken)
    for field, value in [(0, 3), (19, 0x7FFFFFFF), (19, 512)]:
        invalid = bytearray(data)
        struct.pack_into(">I", invalid, geo + 4 * field, value)
        broken.write_bytes(invalid)
        run(probe, "m11-reject", broken)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as path:
        check(sys.argv[1], Path(path))

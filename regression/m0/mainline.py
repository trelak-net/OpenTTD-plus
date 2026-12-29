"""Check the movable bridge after loading and reject malformed main lines."""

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
    sample = directory / "main.sav"
    damaged = directory / "broken.sav"
    run(probe, "m11-create", directory / "before.sav", base)
    first = run(probe, "m4-create", base, sample)
    second = run(probe, "m4-check", sample)
    if first[-1] != second[-1] or not first[-1].startswith(b"T15 "):
        raise RuntimeError("The opening time changed on load")
    print(first[-2].decode(), first[-1].decode())
    data = sample.read_bytes()
    start = data.index(b"MAIN") + 8

    def word(i):
        return struct.unpack_from(">I", data, start + i * 4)[0]

    if word(2) != 5 or word(3) != 1:
        raise RuntimeError("Missing decks or movable bridge")
    section = 4
    for _ in range(word(2)):
        section += 12 + word(section + 7)
    for field, value in [
        (0, 2),
        (1, 1),
        (4, 0),
        (5, 255),
        (8, 0),
        (10, 0),
        (28, 99),
        (section + 3, 7),
        (section + 4, 0),
    ]:
        invalid = bytearray(data)
        struct.pack_into(">I", invalid, start + 4 * field, value)
        damaged.write_bytes(invalid)
        run(probe, "m11-reject", damaged)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as path:
        check(sys.argv[1], Path(path))

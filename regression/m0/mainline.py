"""Check the movable bridge after loading and reject malformed main lines."""

import shutil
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
    crossing = directory / "crossing.sav"
    removed = directory / "removed.sav"
    legacy = directory / "legacy.sav"
    shutil.copyfile(Path(__file__).with_name("mainline-m6.sav"), legacy)
    run(probe, "m4-cross-remove", legacy, directory / "legacy-removed.sav")
    run(probe, "m4-cross-create", base, crossing)
    run(probe, "m4-cross-remove", crossing, removed)
    run(probe, "m4-cross-end", removed)
    for suffix in (".owner", ".axis", ".missing"):
        run(probe, "m11-reject", str(crossing) + suffix)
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

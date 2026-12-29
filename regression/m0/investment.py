"""Check the project balance on reload and reject malformed project records."""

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
    sample = directory / "project.sav"
    damaged = directory / "broken.sav"
    run(probe, "m11-create", directory / "before.sav", base)
    plateau = directory / "plateau.sav"
    road = directory / "crossing.sav"
    stage = run(probe, "m5-plateau", base, plateau)[-1]
    crossing = run(probe, "m5-plateau", plateau, road)[-1]
    complete = run(probe, "m5-plateau", road)[-1]
    if (
        not stage.startswith(b"TEST-001")
        or not stage.split()[:3] == crossing.split()[:3] == complete.split()[:3]
    ):
        raise RuntimeError("Plateau quote changed")
    print(stage.decode(), crossing.decode(), complete.decode())
    first = run(probe, "m5-create", base, sample)
    second = run(probe, "m5-check", sample)
    if first[-1] != second[-1] or not first[-1].startswith(b"M5 total="):
        raise RuntimeError("The construction balance changed on load")
    print(first[-2].decode(), first[-1].decode())
    data = sample.read_bytes()
    start = data.index(b"PROJ") + 8

    def word(i):
        return struct.unpack_from(">I", data, start + i * 4)[0]

    stage = 18 + word(17)
    for _ in range(2):
        stage += 1 + word(stage)
    if word(2) != 1 or word(12) != 1 or word(stage) != 2:
        raise RuntimeError("Missing project or stage")
    stage += 1
    for field, value in [
        (0, 2),
        (1, 0),
        (3, 0),
        (4, 255),
        (6, 9),
        (7, 0),
        (8, 255),
        (12, 3),
        (13, 2),
        (17, 100),
        (18, 0),
        (stage, 0xFFFFFFFF),
        (stage + 5, 0),
        (stage + 9, 0xFFFFFFFF),
        (stage + 10, word(stage + 8) + 1),
        (stage + 11, 0),
    ]:
        invalid = bytearray(data)
        struct.pack_into(">I", invalid, start + 4 * field, value)
        damaged.write_bytes(invalid)
        run(probe, "m11-reject", damaged)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as path:
        check(sys.argv[1], Path(path))

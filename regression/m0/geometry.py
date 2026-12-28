"""Reopen the graded tracks and compare movement from a save on the diverging route."""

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
    after = directory / "after.sav"
    grades = directory / "grades.sav"
    branch = directory / "branch.sav"
    broken = directory / "broken.sav"
    run(probe, "m11-create", directory / "before.sav", after)
    initial = run(probe, "m2-create", after, grades, branch)
    restored = run(probe, "m2-check", grades, branch)
    reference = [line for line in initial if line.startswith(b"step ")]
    if not reference or reference != [
        line for line in restored if line.startswith(b"step ")
    ]:
        raise RuntimeError("The train changed position or speed after loading")
    print(f"Compared {len(reference)} ticks on a graded branch")

    data = branch.read_bytes()
    offset = data.index(b"GEO2")
    if struct.unpack_from(">IIII", data, offset + 8) != (1, 2, 1, 3):
        raise RuntimeError("Missing route or train distances")
    for field, value in [
        (2, 2),  # version
        (3, 1),  # next ID
        (4, 0xFFFFFFFF),  # count
        (9, 1),  # self reference
        (10, 2),  # missing portal block
        (13, 256),  # shape
        (14, 33),  # radius
        (16, 7),  # grade
        (20, 2),  # unavailable route
        (21, 0xFFFFFFFF),  # vehicle
        (22, 0),  # missing distance
        (22, 70000),  # beyond the exit
        (22, 42),  # does not match XY
    ]:
        invalid = bytearray(data)
        struct.pack_into(">I", invalid, offset + 4 * field, value)
        broken.write_bytes(invalid)
        run(probe, "m11-reject", broken)
    # Drop one cursor and adjust both counts so the chunk is structurally valid.
    incomplete = bytearray(data)
    size = struct.unpack_from(">I", data, offset + 4)[0]
    struct.pack_into(">I", incomplete, offset + 4, size - 8)
    struct.pack_into(">I", incomplete, offset + 20, 2)
    del incomplete[offset + size : offset + size + 8]
    broken.write_bytes(incomplete)
    run(probe, "m11-reject", broken)
    results = run(probe, "m2-routes", after)
    journeys = [line for line in results if line.startswith(b"M2 shape=")]
    if len(journeys) != 34:
        raise RuntimeError("Incomplete junction matrix")
    print(f"Checked {len(journeys)} routes and acceleration models")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as path:
        check(sys.argv[1], Path(path))

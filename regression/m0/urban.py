"""Replay a simultaneous platform stop and check damaged station saves."""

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
    city = directory / "city.sav"
    damaged = directory / "damaged.sav"
    run(probe, "m11-create", directory / "before.sav", base)
    original = run(probe, "m3-create", base, city)
    loaded = run(probe, "m3-check", city)
    moving = Path(str(city) + ".moving")
    run(probe, "m3-check", moving)
    run(probe, "m3-check", str(city) + ".waiting")
    run(probe, "m3-check", str(city) + ".reverse")
    transit = moving.read_bytes()
    offset = transit.index(b"URST") + 8
    if struct.unpack_from(">I", transit, offset)[0] != 2:
        raise RuntimeError("Missing transit version")
    booking = 2 + 15
    for field, value in [
        (0, 1),
        (booking + 1, 201),
        (booking + 6, 3),
        (booking + 6, 5),
        (booking + 8, 1),
    ]:
        invalid = bytearray(transit)
        struct.pack_into(">I", invalid, offset + field * 4, value)
        damaged.write_bytes(invalid)
        run(probe, "m11-reject", damaged)

    def trace(lines):
        return [s for s in lines if s.startswith((b"step ", b"M3 "))]

    if len(trace(original)) < 100 or trace(original) != trace(loaded):
        raise RuntimeError("The station changed after loading")
    print(f"Compared {len(trace(original)) - 1} ticks with both levels in service")
    print(loaded[-1].decode())

    data = city.read_bytes()
    start = data.index(b"URST") + 8
    if struct.unpack_from(">III", data, start) != (1, 2, 1):
        raise RuntimeError("Missing station levels")
    # Two levels. Each has one entrance. The first has two bookings and the second has two lines.
    booking = 2 + 15 + 1
    metro = booking + 2 * 10
    line = metro + 15 + 1
    for field, value in [
        (0, 3),  # version
        (1, 0),  # number of levels
        (2, 0),  # section ID
        (3, 65535),  # missing station
        (4, 2),  # signal mode
        (13, 1),  # metro hold on a railway platform
        (17, 1),  # remote entrance
        (booking, 0xFFFFFFFF),  # missing train
        (booking + 4, 6),  # priority
        (booking + 6, 2),  # conflicting reservations
        (booking + 7, 371),  # remaining dwell
        (metro, 1),  # duplicate level
        (metro + 4, 3),  # invalid running line
        (metro + 5, 0xFFFFFFFF),  # progress
        (line, 3),  # rolling stock
        (line + 1, 0),  # fleet
        (line + 6, 5),  # diagram position
    ]:
        invalid = bytearray(data)
        struct.pack_into(">I", invalid, start + field * 4, value)
        damaged.write_bytes(invalid)
        run(probe, "m11-reject", damaged)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as path:
        check(sys.argv[1], Path(path))

"""Compare the same M1.2 service before and after a process restart."""

import struct
import subprocess
import sys
import tempfile
from pathlib import Path


def run(probe, *args):
    result = subprocess.run([probe, *args], check=True, stdout=subprocess.PIPE)
    return [line for line in result.stdout.splitlines() if line.startswith(b"trace ")]


def check(probe, directory):
    after = directory / "after.sav"
    portal = directory / "portal.sav"
    broken = directory / "broken.sav"
    run(probe, "m11-create", directory / "before.sav", after)
    reference = run(probe, "m12-create", after, portal)
    replay = run(probe, "m12-check", portal)
    if not reference or reference != replay:
        raise RuntimeError("The portal movement or reservation changed on load")
    print(f"Compared {len(reference)} ticks after partial entry")

    data = portal.read_bytes()
    offset = data.index(b"URAI")
    length, version = struct.unpack_from(">II", data, offset + 4)
    if version != 2 or length != 60:
        raise RuntimeError("Unexpected portal chunk")
    # Leave the two marked map tiles without an underground section.
    broken.write_bytes(data[:offset] + data[offset + 8 + length :])
    run(probe, "m11-reject", broken)
    for field, value in [
        (2, 3),  # unknown version
        (6, 33 * 64 + 21),  # entrance does not match the section
        (10, 0),  # orphan portals
        (10, 2),  # invalid connection flag
        (16, 1),  # lower section has no portals
    ]:
        invalid = bytearray(data)
        struct.pack_into(">I", invalid, offset + 4 * field, value)
        broken.write_bytes(invalid)
        run(probe, "m11-reject", broken)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as path:
        check(sys.argv[1], Path(path))

#!/usr/bin/env python3
"""Makes objdata.cache on the PC, so the Vita does not have to collect it while loading parks.

  pack_objdata.py OBJDATA [OUT]     OBJDATA is the folder of RollerCoaster Tycoon 2

Copy the result to ux0:data/OpenRCT2/ on the Vita, next to the folder RCT2. It holds original game
files, so do not share it. The format is described in src/openrct2/platform/VitaPack.h.
"""
import struct
import sys
from pathlib import Path


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    source = Path(sys.argv[1])
    out = Path(sys.argv[2] if len(sys.argv) == 3 else "objdata.cache")
    count = 0
    with out.open("wb") as target:
        for f in sorted(source.rglob("*")):
            if f.is_file() and (data := f.read_bytes()):
                path = f"ux0:data/OpenRCT2/RCT2/ObjData/{f.relative_to(source).as_posix()}".encode()
                target.write(b"ORPK" + struct.pack("<II", len(path), len(data)) + path + data)
                count += 1
    print(f"{out}: {count} files, {out.stat().st_size / 1e6:.0f} MB")


if __name__ == "__main__":
    main()

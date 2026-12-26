#!/usr/bin/env python3
"""Packs the VPK. Needs Pillow for the pictures.

  pack.py --data DIR --build DIR --out FILE.vpk

DIR of --data is the "data" folder of an official OpenRCT2 release with the same
version (language, object, sequence, g2.dat ...). Original RCT2 files are never packed.
"""
import argparse
import io
import struct
import zipfile
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
TEMPLATE = """<?xml version="1.0" encoding="utf-8"?>
<livearea style="a1" format-ver="01.00" content-rev="1">
  <livearea-background><image>bg.png</image></livearea-background>
  <gate><startup-image>startup.png</startup-image></gate>
</livearea>
"""


def object_pack(data: Path) -> bytes:
    """All objects in one file, see src/openrct2/platform/VitaPack.h."""
    out = io.BytesIO()
    for f in sorted((data / "object").rglob("*")):
        if f.is_file():
            path, content = f"app0:data/{f.relative_to(data).as_posix()}".encode(), f.read_bytes()
            out.write(b"ORPK" + struct.pack("<II", len(path), len(content)) + path + content)
    return out.getvalue()


def png(image: Image.Image) -> bytes:
    """The system only accepts pictures with a palette here."""
    out = io.BytesIO()
    image.convert("RGB").quantize(256).save(out, "PNG")
    return out.getvalue()


def pictures() -> dict[str, bytes]:
    logo = Image.open(ROOT / "resources/logo/icon_x512.png").convert("RGBA")

    def scene(size, logo_size, position):
        width, height = size
        image = Image.new("RGB", size)
        draw = ImageDraw.Draw(image)
        for y in range(height):
            t = y / height
            draw.line([(0, y), (width, y)], fill=(int(60 + 90 * t), int(130 + 70 * t), int(200 + 30 * t)))
        draw.ellipse([-width // 3, int(height * 0.72), width + width // 3, height * 2], fill=(74, 134, 56))
        small = logo.resize((logo_size, logo_size), Image.LANCZOS)
        image.paste(small, position, small)
        return png(image)

    icon = Image.new("RGB", (128, 128), (60, 130, 200))
    small = logo.resize((112, 112), Image.LANCZOS)
    icon.paste(small, (8, 8), small)
    return {
        "sce_sys/icon0.png": png(icon),
        "sce_sys/livearea/contents/bg.png": scene((840, 500), 300, (270, 60)),
        "sce_sys/livearea/contents/startup.png": scene((280, 158), 120, (80, 14)),
    }


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--data", type=Path, required=True)
    p.add_argument("--build", type=Path, required=True)
    p.add_argument("--out", type=Path, required=True)
    a = p.parse_args()
    with zipfile.ZipFile(a.out, "w", zipfile.ZIP_DEFLATED) as z:
        z.write(a.build / "eboot.bin", "eboot.bin")
        z.write(a.build / "param.sfo", "sce_sys/param.sfo")
        for name, data in pictures().items():
            z.writestr(name, data)
        z.writestr("sce_sys/livearea/contents/template.xml", TEMPLATE)
        for f in ("distribution/changelog.txt", "contributors.md", "licence.txt", "vita/third-party.txt"):
            z.write(ROOT / f, "doc/" + Path(f).name)
        for f in sorted(a.data.rglob("*")):
            name = f.relative_to(a.data).as_posix()
            if f.is_file() and not name.startswith(("shaders/", "object/")):
                z.write(f, "data/" + name)
        z.writestr("data/object.pack", object_pack(a.data))
        # Compiled by the game on a Vita with libshacccg.suprx, see "Shaders" in readme.md.
        for f in sorted((ROOT / "vita/shaders").glob("*.bin")):
            z.write(f, "data/shaders/" + f.name)
    print(f"{a.out}: {a.out.stat().st_size / 1e6:.1f} MB")


if __name__ == "__main__":
    main()

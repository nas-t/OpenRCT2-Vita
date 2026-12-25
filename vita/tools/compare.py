#!/usr/bin/env python3
"""Compares the OpenGL renderer with the software renderer: compare.py NAME [WEATHER]

The running game draws the same moment with both and this prints how many pixels are different.
If there are some, shots/NAME-diff.png shows both pictures and the differences. WEATHER is a number from Weather.h and stays.
Needs Pillow and numpy."""
import sys, time
sys.path.insert(0, str(__import__("pathlib").Path(__file__).parent))
import numpy as np
from PIL import Image
import rct


def compare(name, weather=""):
    out = f"{rct.DATA}/compare.bin"
    if rct.v.read(out) is not None:
        rct.v.delete(out)
    rct.v.write(f"{rct.DATA}/compare.txt", weather.encode())
    for _ in range(40):
        time.sleep(0.5)
        data = rct.v.read(out)
        if data is not None and len(data) > 1032:
            W, H = (int(n) for n in np.frombuffer(data[-8:], np.uint32))
            if len(data) == 3 * W * H + 1032:
                break
    else:
        print(f"{name}: no answer")
        return None
    data = np.frombuffer(data, np.uint8)
    screen, soft, new = data[:3 * W * H].reshape(3, H, W)
    colours = data[3 * W * H:-8].reshape(256, 4)[:, :3]
    a, b = soft != new, soft != screen
    print(f"{name}: {a.sum()} different when drawn again, {b.sum()} on the screen, {len(np.unique(soft))} colours used")
    Image.fromarray(colours[new]).save(rct.ROOT / f"shots/{name}-gl.png")
    if a.any() or b.any():
        mark = np.zeros((H, W, 3), np.uint8)
        mark[a] = (255, 0, 0)
        mark[b & ~a] = (255, 255, 0)
        Image.fromarray(np.vstack([np.hstack([colours[soft], colours[new]]), np.hstack([colours[screen], mark])])).save(
            rct.ROOT / f"shots/{name}-diff.png")
        for y, x in np.argwhere(a)[:5]:
            print(f"   x {x} y {y}: software {soft[y, x]}, OpenGL {new[y, x]}")
    return int(a.sum()), int(b.sum())


if __name__ == "__main__":
    compare(*(sys.argv[1:3] or ["compare"]))

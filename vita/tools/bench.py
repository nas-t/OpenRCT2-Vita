#!/usr/bin/env python3
"""Deploys the build and prints milliseconds per frame, with the window of the scenario open and closed."""
import sys, time, re
sys.path.insert(0, str(__import__("pathlib").Path(__file__).parent))
import rct

SCENARIO = next((a for a in sys.argv[1:] if not a.startswith("-")), "ux0:data/OpenRCT2/RCT2/Scenarios/Six Flags Magic Mountain.SC6")


def lines():
    text = (rct.v.read(f"{rct.DATA}/stats.txt") or b"").decode()
    return [l for l in text.splitlines() if re.search(r"tick ([4-9]\d|1\d\d|2\d\d) x", l) and " object " not in l]


def show(title, rows):
    total = {}
    for row in rows:
        for name, count, us in re.findall(r"(\w+) (\d+) x (\d+) us", row):
            n, t = total.get(name, (0, 0))
            total[name] = (n + int(count), t + int(count) * int(us))
    frames, ticks = total["paint"][0], total["tick"][0]
    seconds = 5 * len(rows)
    print(f"== {title}: {frames / seconds:.1f} FPS, {ticks / seconds:.1f} ticks/s; ms per frame (calls), per tick")
    print("  ".join(f"{n} {t / 1000 / frames:.2f}({c / frames:.0f}) {t / 1000 / ticks:.2f};" for n, (c, t) in total.items()))


def wait(count):
    for _ in range(50):
        rows = lines()
        if len(rows) >= count:
            return rows
        time.sleep(1.5)
    sys.exit("no measurements")


if "--no-deploy" not in sys.argv:
    rct.deploy()
rct.run(SCENARIO)
time.sleep(26)
first = wait(3)[1:3]  # the first line may include loading
show("window open", first)
rct.v.cmd("press triangle; wait 120ms; release triangle")
done = len(lines())
show("window closed", wait(done + 3)[done + 1:done + 3])
rct.shot("bench")

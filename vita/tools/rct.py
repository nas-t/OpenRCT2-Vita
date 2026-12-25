#!/usr/bin/env python3
"""Tests OpenRCT2 on a real Vita on which vitacompanion runs.

See vita.py for how to set the address of the Vita. The folder WORK (default: the folder that
contains this repository) holds build, shots and dumps.

  rct.py deploy          copy build/eboot.bin into the installed app
  rct.py run [ARG ...]   (re)start with these command line arguments
  rct.py shot [NAME]     screenshot to shots/NAME.jpg
  rct.py log             both log files
  rct.py do "COMMANDS"   vitacompanion commands, e.g. "press cross; wait 80ms; release cross"
  rct.py tap X Y         touch the screen, 960x544 coordinates
  rct.py crash           fetch and explain the newest crash dump
  rct.py reindex         remove the caches of the object lists
  rct.py stats           speed and memory, needs debug.txt (see VitaStats.h)
  rct.py dump it-hangs   end it with a core dump and explain that
  rct.py clean           remove the files for tests, so that the game starts normally
  rct.py quit
"""
import os, sys, time, subprocess
from pathlib import Path

from vita import WORK as ROOT, Vita, VitaError, address

APP = "ORCT00002"
DATA = "ux0:data/OpenRCT2"
v = Vita(address())


def stop():
    try:
        v.cmd(f"quit {APP}")
    except VitaError:
        pass  # it does not run


def deploy():
    stop()
    time.sleep(1)
    v.write(f"ux0:app/{APP}/eboot.bin", (ROOT / os.environ.get("BUILD", "build") / "eboot.bin").read_bytes())


def run(*args):
    stop()
    time.sleep(1)
    v.write(f"{DATA}/args.txt", "\n".join(args).encode())
    v.write(f"{DATA}/debug.txt", b"")
    v.cmd("screen on")
    print(v.cmd(f"launch {APP}"))


def shot(name="now"):
    path = ROOT / f"shots/{name}.jpg"
    path.parent.mkdir(exist_ok=True)
    path.write_bytes(v.screenshot())
    print(path)


def log():
    for name in ("log.txt", "log-errors.txt"):
        print(f"--- {name}\n" + (v.read(f"{DATA}/{name}") or b"").decode("utf-8", "replace")[-6000:])


def reindex():
    """Removes the caches OpenRCT2 made, it builds them again."""
    stop()
    for name in ("objects.idx", "tracks.idx", "scenarios.idx"):
        if v.read(f"{DATA}/{name}") is not None:
            v.delete(f"{DATA}/{name}")


def stats():
    print((v.read(f"{DATA}/stats.txt") or b"").decode()[-1500:])


def dump(really=""):
    """Ends the program with a core dump, to see where it hangs.

    The whole Vita stopped once after this was used while a park was loading. So only for a program that hangs without file access."""
    if really != "it-hangs":
        sys.exit("only for a program that hangs, never while it loads: rct.py dump it-hangs")
    before = v.dumps()
    v.write(f"{DATA}/dump.txt", b"")
    for _ in range(60):
        time.sleep(1)
        new = [n for n in v.dumps() - before if not n.endswith(".tmp")]
        if new:
            return crash()
    print("no dump")


def clean():
    stop()
    time.sleep(1)
    for name in ("args.txt", "debug.txt", "stats.txt", "big.park"):
        if v.read(f"{DATA}/{name}") is not None:
            v.delete(f"{DATA}/{name}")


def do(line):
    print(v.cmd(line))


def tap(x, y):
    do(f"press front-touch 0 {int(x) * 2} {int(y) * 2}; wait 80ms; release front-touch 0")


def crash():
    names = sorted(n for n in v.dumps() if not n.endswith(".tmp"))
    if not names:
        return print("no dump")
    path = ROOT / "dumps" / names[-1]
    path.parent.mkdir(exist_ok=True)
    path.write_bytes(v.read(f"ux0:data/{names[-1]}"))
    print(path)
    subprocess.run([sys.executable, str(Path(__file__).with_name("stacks.py")), str(path), str(ROOT / os.environ.get("BUILD", "build") / "openrct2")])


if __name__ == "__main__":
    commands = dict(clean=clean, deploy=deploy, run=run, shot=shot, log=log, do=do, tap=tap, crash=crash, reindex=reindex, stats=stats, dump=dump, quit=stop)
    if len(sys.argv) < 2 or sys.argv[1] not in commands:
        sys.exit(__doc__)
    commands[sys.argv[1]](*sys.argv[2:])

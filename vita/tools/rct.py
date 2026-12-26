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
  rct.py crash           explain the newest crash file on the Vita
                         after a restart of the Vita, the next two need --start-agent --launch once
  rct.py profile [ARGS]  which functions take the time while it runs, e.g. --seconds 10
  rct.py gdb [ARGS]      server for one GDB session, e.g. --launch
  rct.py reindex         remove the caches of the object lists
  rct.py stats           speed and memory, needs debug.txt (see VitaStats.h)
  rct.py clean           remove the files for tests, so that the game starts normally
  rct.py quit

crash, profile and gdb are the tools of VitaDbg (https://github.com/nas-t/VitaDbg), found through the environment
variable VITADBG or in a folder VitaDbg in WORK or next to it. Read its docs/agents.md before you use them.
"""
import os, sys, time, subprocess
from pathlib import Path

from vita import WORK as ROOT, Vita, VitaError, address

ELF = ROOT / os.environ.get("BUILD", "build") / "openrct2"  # must be from the same build as the installed eboot.bin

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


def vitadbg(tool, *args):
    folders = [Path(os.environ["VITADBG"])] if "VITADBG" in os.environ else [ROOT / "VitaDbg", ROOT.parent / "VitaDbg"]
    if "--start-agent" in args:
        stop()  # or the Vita asks if it may close the game, and nobody answers
    path = next((p for f in folders if (p := f / "tools" / tool).exists()), None)
    if path is None:
        sys.exit("Get VitaDbg 0.2.0 or newer from https://github.com/nas-t/VitaDbg and set VITADBG to its folder")
    sys.exit(subprocess.run([sys.executable, str(path), *map(str, args)]).returncode)


def crash():
    path = ROOT / "dumps/crash.psp2dmp"
    path.parent.mkdir(exist_ok=True)
    vitadbg("vdb_crash.py", v.host, "--elf", ELF, "--save", path)


def profile(*args):
    vitadbg("vdb_profile.py", v.host, APP, "--elf", ELF, *args)


def gdb(*args):
    vitadbg("vdb_gdb.py", v.host, APP, *args)


if __name__ == "__main__":
    commands = dict(clean=clean, deploy=deploy, run=run, shot=shot, log=log, do=do, tap=tap, crash=crash, reindex=reindex, stats=stats, profile=profile, gdb=gdb, quit=stop)
    if len(sys.argv) < 2 or sys.argv[1] not in commands:
        sys.exit(__doc__)
    commands[sys.argv[1]](*sys.argv[2:])

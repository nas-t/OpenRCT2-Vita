#!/usr/bin/env python3
"""Copies a folder to the Vita over vitacompanion's FTP server.

  upload.py LOCAL REMOTE [--jobs N]     e.g. upload.py "…/Data" ux0:data/OpenRCT2/RCT2/Data

Files that already exist with the same size are skipped, so an interrupted
copy continues. Nothing is deleted. The address of the Vita is
in the environment variable VITA_HOST or in lab/host.txt of VitaDbg.
"""
import argparse, ftplib, os, queue, sys, threading, time
from pathlib import Path

HOST = Path(__file__).resolve().parents[4] / "VitaDbg/lab/host.txt"


def connect(host):
    ftp = ftplib.FTP()
    ftp.connect(host, 1337, timeout=30)
    ftp.login()
    return ftp


def listing(ftp, path):
    lines = []
    try:
        ftp.cwd("/" + path)
        ftp.retrlines("LIST", lines.append)
    except ftplib.error_perm:
        return None
    out = {}
    for line in lines:
        p = line.split(maxsplit=8)
        if len(p) == 9:
            out[p[8]] = int(p[4])
    return out


def main():
    a = argparse.ArgumentParser()
    a.add_argument("local", type=Path)
    a.add_argument("remote")
    a.add_argument("--jobs", type=int, default=3)
    a = a.parse_args()
    host = os.environ.get("VITA_HOST") or HOST.read_text().strip()
    ftp = connect(host)
    todo, total = queue.Queue(), 0
    dirs = [a.local] + sorted(d for d in a.local.rglob("*") if d.is_dir())
    parts = a.remote.rstrip("/").split("/")
    for i in range(2, len(parts) + 1):
        try:
            ftp.mkd("/" + "/".join(parts[:i]))
        except ftplib.error_perm:
            pass
    for d in dirs:
        rel = d.relative_to(a.local).as_posix()
        remote = a.remote if rel == "." else f"{a.remote}/{rel}"
        have = listing(ftp, remote)
        if have is None:
            ftp.mkd("/" + remote)
            have = {}
        for f in sorted(d.iterdir()):
            if f.is_file() and have.get(f.name) != f.stat().st_size:
                todo.put((f, f"{remote}/{f.name}"))
                total += f.stat().st_size
    ftp.close()
    count = todo.qsize()
    print(f"{count} files, {total / 1e6:.1f} MB", flush=True)
    done, failed, lock, start = [0, 0], [], threading.Lock(), time.time()

    def work():
        ftp = None
        while True:
            try:
                f, r = todo.get_nowait()
            except queue.Empty:
                break
            for attempt in range(4):
                try:
                    ftp = ftp or connect(host)
                    with f.open("rb") as s:
                        ftp.storbinary("STOR /" + r, s, 65536)
                    break
                except (OSError, EOFError, ftplib.Error) as e:
                    error, ftp = e, None
                    time.sleep(2)
            else:
                failed.append((r, error))
                continue
            with lock:
                done[0] += 1
                done[1] += f.stat().st_size
                if done[0] % 50 == 0 or f.stat().st_size > 5e6:
                    s = time.time() - start
                    print(f"{done[0]}/{count} {done[1] / 1e6:.0f} MB {done[1] / 1e6 / s:.2f} MB/s", flush=True)

    threads = [threading.Thread(target=work) for _ in range(a.jobs)]
    [t.start() for t in threads]
    [t.join() for t in threads]
    for r, e in failed:
        print("FAILED", r, e)
    print(f"done, {done[0]} files in {time.time() - start:.0f} s")
    return 1 if failed else 0


sys.exit(main())

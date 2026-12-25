"""Talks to vitacompanion on the Vita: files over FTP (port 1337) and commands (port 1338).

The address of the Vita is in the environment variable VITA_HOST or in the file host.txt
in the folder WORK, by default the folder that contains this repository.
"""
import contextlib, ftplib, io, os, re, socket, sys, time
from pathlib import Path

WORK = Path(os.environ.get("WORK") or Path(__file__).resolve().parents[3])
SCREENSHOTS = "ux0:picture/SCREENSHOT"


class VitaError(Exception):
    pass


def address() -> str:
    file = WORK / "host.txt"
    host = os.environ.get("VITA_HOST") or (file.read_text().strip() if file.exists() else "")
    return host or sys.exit(f"Set VITA_HOST to the address of the Vita, or write it to {file}")


class Vita:
    def __init__(self, host: str):
        self.host = host

    @contextlib.contextmanager
    def ftp(self):
        ftp = ftplib.FTP()
        ftp.connect(self.host, 1337, timeout=15)
        try:
            ftp.login()
            yield ftp
        finally:
            ftp.close()

    def read(self, path: str) -> bytes | None:
        """None if the file does not exist."""
        data = io.BytesIO()
        with self.ftp() as ftp:
            try:
                ftp.retrbinary(f"RETR /{path}", data.write)
            except ftplib.error_perm:
                return None
        return data.getvalue()

    def write(self, path: str, data: bytes) -> None:
        with self.ftp() as ftp:
            ftp.storbinary(f"STOR /{path}", io.BytesIO(data))
        if self.read(path) != data:
            raise VitaError(f"{path} differs after the upload")

    def delete(self, path: str) -> None:
        with self.ftp() as ftp, contextlib.suppress(ftplib.error_perm):
            ftp.delete(f"/{path}")

    def ls(self, path: str) -> list[str]:
        """Empty if the folder does not exist."""
        with self.ftp() as ftp:
            try:
                return names(ftp, path)
            except ftplib.error_perm:
                return []

    def cmd(self, line: str) -> str:
        """Several commands are separated with semicolons."""
        with socket.create_connection((self.host, 1338), timeout=20) as s:
            s.sendall(line.encode("ascii") + b"\n")
            answer = b""
            while part := s.recv(4096):
                answer += part
        text = answer.decode("utf-8", "replace").strip()
        if text.startswith("Error"):
            raise VitaError(f"{line}: {text}")
        return text

    def dumps(self) -> set[str]:
        return {name for name in self.ls("ux0:data") if name.startswith("psp2core")}

    def screenshot(self, seconds=15.0) -> bytes:
        """Takes a screenshot and removes the picture from the Vita again."""
        old = self._pictures()
        self.cmd("screenshot")
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            time.sleep(0.5)
            for path in self._pictures() - old:
                data = self.read(path) or b""
                if path.endswith(".jpg") and data.endswith(b"\xff\xd9"):  # completely written
                    self.delete(path)
                    return data
        raise VitaError("no screenshot")

    def _pictures(self) -> set[str]:
        """The Vita spreads them over many folders, so use one connection for all."""
        with self.ftp() as ftp:
            return {f"{SCREENSHOTS}/{folder}/{name}" for folder in names(ftp, SCREENSHOTS)
                    if re.fullmatch(r"[\w-]+", folder) for name in names(ftp, f"{SCREENSHOTS}/{folder}")}


def names(ftp, path: str) -> list[str]:
    lines: list[str] = []
    ftp.cwd(f"/{path}")
    ftp.retrlines("LIST", lines.append)
    return [parts[8] for line in lines if len(parts := line.split(maxsplit=8)) == 9]

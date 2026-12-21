#!/usr/bin/env python3
"""Optional full-sized UTF-8 check for the public CLI. Needs about 240 MiB of temporary disk."""
import argparse
import hashlib
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as f:
        for piece in iter(lambda: f.read(1024*1024), b""):
            h.update(piece)
    return h.digest()

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("cli", type=Path, help="Path to LSB-Inator-CLI")
    p.add_argument("photo", type=Path, help="Local PNG or JPEG, 1280 x 800 or larger")
    args = p.parse_args()
    program, photo = args.cli.resolve(strict=True), args.photo.resolve(strict=True)
    password = b"test only 64817\n"
    with TemporaryDirectory(prefix="large-txt-") as temp:
        d = Path(temp)
        def run(*cmd, ok=True):
            r = subprocess.run([program, *cmd], cwd=d, input=password, capture_output=True, timeout=360)
            if (r.returncode == 0) != ok:
                raise RuntimeError((r.returncode, r.stderr.decode("utf8", "replace")))
            print(r.stdout.decode("utf8", "replace").strip(), flush=True)
        before = digest(photo)
        text = d / "source.txt"
        block = ("Вечер на озере. Это повторяющийся текст.\r\n"*1000).encode()
        left = 64 * 1024 * 1024
        with text.open("wb") as f:
            while left >= len(block):
                f.write(block)
                left -= len(block)
            f.write(b"."*left)
        assert text.stat().st_size == 64*1024*1024
        run("hide", photo, text, "sent.png")
        run("reveal", "sent.png", "restored.txt")
        assert digest(text) == digest(d/"restored.txt")
        with text.open("ab") as f:
            f.write(b".")
        run("hide", photo, text, "overflow.png", ok=False)
        assert not (d/"overflow.png").exists() and digest(photo) == before
        print("OK. 64 MiB identical. 64 MiB + 1 byte refused. Source unchanged.")

if __name__ == "__main__":
    main()

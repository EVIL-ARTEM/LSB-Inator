#!/usr/bin/env python3
"""Run the optional codec-only JPEG matrix on three local photographs.

Requirements: Python 3.9+, Pillow 9.1+ and the opt-in messenger_probe target.
The probe uses synthetic test blocks. The production CLI is covered separately.
"""
import argparse
import csv
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from PIL import Image, ImageOps

PROFILES = ((0, 90), (0, 75), (0, 50), (1280, 80), (1080, 75), (960, 65),
            (800, 75), (640, 85), (640, 65), (480, 75), (360, 55))
SIZES = ((1920, 1080), (1280, 960), (1080, 1440))

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("probe", type=Path, help="path to the messenger_probe binary")
    p.add_argument("photo", nargs=3, type=Path)
    p.add_argument("--csv", type=Path, help="create a new UTF-8 report")
    args = p.parse_args()
    program = args.probe.resolve(strict=True)
    rows = []
    with TemporaryDirectory(prefix="lsb-recompress-") as temp:
        root = Path(temp)
        names = []
        for i, path in enumerate(args.photo):
            filename = f"src{i}.png"
            with Image.open(path) as photo:
                im = ImageOps.fit(photo.convert("RGB"), SIZES[i], method=Image.Resampling.LANCZOS)
                im.save(root / filename, compress_level=1)
            names.append(filename)

        def run(op, block, files):
            r = subprocess.run([program, op, str(block), *files], cwd=root, capture_output=True,
                               timeout=180, encoding="utf-8", errors="replace")
            lines = [line.split("\t") for line in r.stdout.splitlines()]
            if r.returncode not in (0, 1) or len(lines) != len(files) or [x[0] for x in lines] != files:
                raise RuntimeError((r.returncode, r.stdout, r.stderr))
            return lines

        for block in (128, 450, 1100):
            embedded = run("put", block, names)
            for i, fields in enumerate(embedded):
                if fields[1] != "EMBED":
                    raise RuntimeError(fields)
                targets = []
                with Image.open(root / (names[i] + ".stego.jpg")) as marked:
                    for side, q in PROFILES:
                        received = marked.copy()
                        if side and side < max(marked.size):
                            ratio = side / max(marked.size)
                            received = received.resize(tuple(round(x * ratio) for x in marked.size),
                                                       Image.Resampling.LANCZOS)
                        name = f"trial_{i}_{side}_{q}.jpg"
                        received.save(root / name, quality=q, subsampling=2, optimize=False)
                        targets.append(name)
                for (side, q), result in zip(PROFILES, run("read", block, targets)):
                    success = result[1] == "OK"
                    rows.append((i+1, *SIZES[i], block, fields[2], fields[3],
                                 side or max(SIZES[i]), q, int(success), result[4] if success else ""))
    header = ("photo", "width", "height", "block_bytes", "grid", "copies", "max_side",
              "jpeg_quality", "recovered", "corrected_bytes")
    if args.csv:
        with args.csv.open("x", encoding="utf8", newline="") as stream:
            report = csv.writer(stream, lineterminator="\n")
            report.writerow(header)
            report.writerows(rows)
    print("Exact recoveries:", sum(row[8] for row in rows), "/", len(rows))
    for side, q in PROFILES:
        sample = [r[8] for r in rows if r[6] == (side or max(r[1:3])) and r[7] == q]
        print(side or "original", q, sum(sample), "/", len(sample))
    return 0

if __name__ == "__main__":
    sys.exit(main())

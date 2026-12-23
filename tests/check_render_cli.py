#!/usr/bin/env python3
"""Exercise the static renderer command and its sibling lookup."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

if not __debug__:
    raise RuntimeError("Renderer CLI checks require Python assertions enabled")


def main():
    assert len(sys.argv) == 3
    executable = Path(sys.argv[1])
    fixture = Path(sys.argv[2]).resolve()
    assert executable.is_absolute() and executable.is_file() and fixture.is_file()

    def invoke(*args, cwd=None):
        return subprocess.run([str(executable), *(str(arg) for arg in args)], cwd=cwd,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                              timeout=25, check=False)

    def image(result, width, height):
        assert result.returncode == 0, (result.returncode, result.stderr)
        header = f"P6\n{width} {height}\n255\n".encode("ascii")
        assert result.stdout.startswith(header)
        pixels = result.stdout[len(header):]
        assert len(pixels) == width * height * 3
        return pixels

    def pixel(pixels, width, x, y):
        offset = (y * width + x) * 3
        return pixels[offset:offset + 3]

    def rejected(*args, code=1, cwd=None):
        result = invoke(*args, cwd=cwd)
        assert result.returncode == code and not result.stdout and result.stderr, (args, result.returncode)
        return result

    wide = image(invoke(fixture), 800, 600)
    assert pixel(wide, 800, 0, 0) == bytes.fromhex("17324d")
    assert pixel(wide, 800, 0, 100) == bytes.fromhex("eaf2ef")
    narrow = image(invoke(fixture, 320, 240, 150), 320, 240)
    assert pixel(narrow, 320, 0, 0) == bytes.fromhex("eaf2ef")
    assert narrow != wide[:len(narrow)]
    for args in ((fixture, "0", "240"), (fixture, "1025", "240"),
                 (fixture, "320", "0"), (fixture, "320", "769"),
                 (fixture, "320", "240", "16777217"),
                 (fixture, "-1", "240"), (fixture, "1x", "240"),
                 (fixture, "320"), (fixture, "320", "240", "0", "extra")):
        rejected(*args, code=2)
    rejected(code=2)
    with tempfile.TemporaryDirectory(prefix="srvr-render-cli-") as temporary:
        root = Path(temporary)
        empty = root / "empty.html"
        empty.write_bytes(b"")
        rejected(empty)
        rejected(root / "missing.html")
        rejected(root)
        fifo = root / "pipe"
        os.mkfifo(fifo)
        rejected(fifo)
        deep = root / "deep.html"
        deep.write_bytes(b"<div>" * 160)
        assert b"Renderer rejected the page" in rejected(deep).stderr
        maximum = root / "maximum.html"
        suffix = b"--><p>Valid</p>"
        maximum.write_bytes(b"<!--" + b"x" * (1024 * 1024 - 4 - len(suffix)) + suffix)
        assert maximum.stat().st_size == 1024 * 1024
        image(invoke(maximum, 64, 64), 64, 64)
        maximum.write_bytes(maximum.read_bytes() + b"x")
        rejected(maximum)
        link = root / "linked renderer"
        link.symlink_to(executable)
        linked = subprocess.run([str(link), str(fixture), "320", "240", "150"], cwd=root,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                timeout=25, check=False)
        assert image(linked, 320, 240) == narrow
    print("renderer CLI tests passed")


if __name__ == "__main__":
    main()

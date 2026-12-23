#!/usr/bin/env python3
"""Check renderer CLI rejection and a dummy-window launch and shutdown."""

import os
from pathlib import Path
import signal
import struct
import subprocess
import sys
import tempfile
import time


def has_banner(path):
    """Accept only a complete, uncompressed 24-bit BMP with the page banner."""
    try:
        data = path.read_bytes()
        if len(data) < 54 or data[:2] != b"BM":
            return False
        offset = struct.unpack_from("<I", data, 10)[0]
        dib = struct.unpack_from("<I", data, 14)[0]
        width, height, planes, bits, compression = struct.unpack_from("<iiHHI", data, 18)
        if dib < 40 or width <= 0 or height == 0 or planes != 1 or bits != 24 or compression:
            return False
        stride = (width * 3 + 3) & ~3
        if offset < 14 + dib or len(data) < offset + stride * abs(height):
            return False
        return b"\x4d\x32\x17" * 32 in data[offset:]
    except (OSError, struct.error):
        return False


def main():
    if len(sys.argv) != 3:
        print("Usage: check_renderer_window.py EXECUTABLE FIRST_PAGE", file=sys.stderr)
        return 2
    executable = Path(sys.argv[1]).resolve()
    fixture = Path(sys.argv[2]).resolve()
    if not executable.is_file() or not fixture.is_file():
        raise RuntimeError("renderer executable or first-page fixture is missing")

    environment = os.environ.copy()
    environment["SDL_VIDEO_DRIVER"] = "dummy"
    environment["SDL_VIDEODRIVER"] = "dummy"
    environment["SDL_VIDEO_DUMMY_SAVE_FRAMES"] = "1"
    environment["SDL_NO_SIGNAL_HANDLERS"] = "0"
    # Any premature SDL initialization fails distinctly, proving these
    # argument/input failures are handled before video startup.
    negative_environment = environment.copy()
    negative_environment["SDL_VIDEO_DRIVER"] = "srvr-invalid-video-driver"
    negative_environment["SDL_VIDEODRIVER"] = "srvr-invalid-video-driver"
    negative_environment["SDL_VIDEO_DUMMY_SAVE_FRAMES"] = "0"

    def check(label, args, status, message):
        result = subprocess.run([str(executable), *args], env=negative_environment,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                timeout=10, check=False)
        if result.returncode != status or result.stdout or result.stderr != message:
            raise AssertionError("{}: status={}, stdout={!r}, stderr={!r}".format(
                label, result.returncode, result.stdout, result.stderr))

    program = "SrvrRenderWindow" if executable.name == "SrvrRenderWindow" else "srvr-render-window"
    usage = ("Usage: {} file.html\n".format(program)).encode("ascii")
    invalid = b"Expected a readable local HTML file of 1 to 1048576 bytes\n"
    with tempfile.TemporaryDirectory(prefix="srvr-render-window-") as directory:
        root = Path(directory)
        empty = root / "empty.html"
        empty.write_bytes(b"")
        oversized = root / "large.html"
        oversized.write_bytes(b"x" * (1024 * 1024 + 1))
        check("missing argument", [], 2, usage)
        check("extra argument", [str(fixture), "unexpected"], 2, usage)
        check("missing file", [str(root / "missing.html")], 1, invalid)
        check("empty file", [str(empty)], 1, invalid)
        check("directory", [str(root)], 1, invalid)
        check("oversized file", [str(oversized)], 1, invalid)
        failed_video = subprocess.run([str(executable), str(fixture)], env=negative_environment,
                                      cwd=root, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                      timeout=10, check=False)
        if (failed_video.returncode != 1 or failed_video.stdout or
                not failed_video.stderr.startswith(b"Cannot initialize video: ")):
            raise AssertionError("invalid video driver: status={}, stdout={!r}, stderr={!r}".format(
                failed_video.returncode, failed_video.stdout, failed_video.stderr))

        process = subprocess.Popen([str(executable), str(fixture)], env=environment, cwd=root,
                                   stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            deadline = time.monotonic() + 10
            ready = False
            while time.monotonic() < deadline:
                if any(has_banner(path) for path in root.glob("SDL_window*-*.bmp")):
                    ready = True
                    break
                if process.poll() is not None:
                    break
                time.sleep(0.02)
            if not ready:
                raise AssertionError("renderer exited or timed out before the page banner appeared")
            process.send_signal(signal.SIGTERM)
            stdout, stderr = process.communicate(timeout=10)
            if process.returncode != 0:
                raise AssertionError("renderer shutdown: status={}, stdout={!r}, stderr={!r}".format(
                    process.returncode, stdout, stderr))
        finally:
            if process.poll() is None:
                process.kill()
            process.communicate()
    print("renderer window input and dummy launch checks passed")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, RuntimeError, AssertionError, subprocess.TimeoutExpired) as error:
        print("renderer window check failed: {}".format(error), file=sys.stderr)
        sys.exit(1)

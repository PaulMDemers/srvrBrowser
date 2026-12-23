#!/usr/bin/env python3
"""Compare the child and XPC renderer CLIs on the same local pages."""

from pathlib import Path
import subprocess
import sys


ROOT = Path(__file__).resolve().parent.parent
PAGES = (
    "tests/fixtures/first-page.html",
    "examples/ferry.html",
    "examples/tag.html",
    "examples/countdown.html",
    "examples/field-record.html",
    "examples/report.html",
    "examples/languages.html",
    "examples/almanac/index.html",
    "examples/script-report.html",  # Inline script must remain inert.
)
VIEWPORTS = ((800, 600, 0), (320, 240, 150))


def render(executable, page, width, height, scroll):
    label = "{} {}x{} scroll {}".format(page, width, height, scroll)
    args = [str(executable), str(ROOT / page), str(width), str(height), str(scroll)]
    try:
        result = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                timeout=30, check=False)
    except subprocess.TimeoutExpired as error:
        raise AssertionError("{}: {} timed out".format(label, executable)) from error
    if result.returncode != 0:
        diagnostic = result.stderr.decode("utf-8", "replace")[:500].strip()
        raise AssertionError("{}: {} exited {}: {}".format(
            label, executable, result.returncode, diagnostic))
    header = "P6\n{} {}\n255\n".format(width, height).encode("ascii")
    if not result.stdout.startswith(header):
        raise AssertionError("{}: {} produced an invalid P6 header".format(label, executable))
    pixels = result.stdout[len(header):]
    if len(pixels) != width * height * 3:
        raise AssertionError("{}: {} produced {} pixel bytes, expected {}".format(
            label, executable, len(pixels), width * height * 3))
    return pixels


def compare(child, xpc, page, width, height, scroll):
    left = render(child, page, width, height, scroll)
    right = render(xpc, page, width, height, scroll)
    if left != right:
        byte = next(i for i, (a, b) in enumerate(zip(left, right)) if a != b)
        pixel = byte // 3
        raise AssertionError("{} {}x{} scroll {}: first differing pixel ({}, {}): {} != {}".format(
            page, width, height, scroll, pixel % width, pixel // width,
            tuple(left[pixel * 3:pixel * 3 + 3]), tuple(right[pixel * 3:pixel * 3 + 3])))


def main():
    if len(sys.argv) != 3:
        print("Usage: check_renderer_parity.py CHILD_CLI XPC_CLI", file=sys.stderr)
        return 2
    child, xpc = (Path(arg).resolve() for arg in sys.argv[1:])
    for executable in (child, xpc):
        if not executable.is_file():
            raise AssertionError("renderer executable missing: {}".format(executable))
    cases = [(page, *viewport) for page in PAGES for viewport in VIEWPORTS]
    cases += [("examples/ferry.html", width, 360, 0) for width in (440, 441)]
    for page, width, height, scroll in cases:
        if not (ROOT / page).is_file():
            raise AssertionError("fixture missing: {}".format(page))
        compare(child, xpc, page, width, height, scroll)
    print("Renderer child/XPC parity passed: {} cases".format(len(cases)))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (AssertionError, OSError) as error:
        print("Renderer parity failed: {}".format(error), file=sys.stderr)
        sys.exit(1)

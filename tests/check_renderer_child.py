#!/usr/bin/env python3
"""Direct private-wire regression; usage: check_renderer_child.py /absolute/path/to/child."""
import errno
import os
import select
import signal
import socket
import struct
import sys
import time

HEADER = struct.Struct(">4s7I")
MAX_REPLY = 32 + 4 * 1024 * 768


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def header(kind=1, ident=7, width=64, height=48, scroll=0, length=1, document_height=0,
           magic=b"SBR1"):
    return HEADER.pack(magic, kind, ident, width, height, scroll, length, document_height)


def wait_child(pid, deadline):
    while time.monotonic() < deadline:
        completed, status = os.waitpid(pid, os.WNOHANG)
        if completed:
            return os.waitstatus_to_exitcode(status)
        time.sleep(0.005)
    raise TimeoutError("renderer did not exit")


def exchange(executable, payload, fragments=False, delayed_tail=None):
    parent, child = socket.socketpair()
    parent.settimeout(5)
    pid = None
    reaped = False
    try:
        pid = os.posix_spawn(executable, [executable], {},
                             file_actions=[(os.POSIX_SPAWN_DUP2, child.fileno(), 3)])
        child.close()
        try:
            if fragments:
                for pos in range(0, len(payload), 3):
                    parent.sendall(payload[pos:pos + 3])
            else:
                parent.sendall(payload)
            if delayed_tail is not None:
                # Wait past a recheck interval. Silence does not delimit a request.
                readable, _, _ = select.select([parent], [], [], 0.2)
                require(not readable, "child replied or exited before request boundary")
                if delayed_tail:
                    parent.sendall(delayed_tail)
            parent.shutdown(socket.SHUT_WR)
        except OSError as exc:
            # A child may close immediately on a malformed header.
            if exc.errno not in (errno.EPIPE, errno.ECONNRESET, errno.ENOTCONN):
                raise
        response = bytearray()
        while True:
            try:
                part = parent.recv(min(65536, MAX_REPLY + 1 - len(response)))
            except ConnectionResetError:
                break
            if not part:
                break
            response.extend(part)
            require(len(response) <= MAX_REPLY, "response exceeds frame limit")
        status = wait_child(pid, time.monotonic() + 5)
        reaped = True
        return status, bytes(response)
    finally:
        parent.close()
        child.close()
        if pid is not None and not reaped:
            try:
                os.kill(pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            os.waitpid(pid, 0)


def check_frame(executable, html, fragments=False, background=None, delayed_tail=None):
    request = header(length=len(html)) + html
    status, response = exchange(executable, request, fragments, delayed_tail)
    require(status == 0 and len(response) >= HEADER.size, "valid render failed")
    magic, kind, ident, width, height, scroll, length, doc_height = HEADER.unpack_from(response)
    require((magic, kind, ident, width, height, scroll, length) ==
            (b"SBR1", 2, 7, 64, 48, 0, 64 * 48 * 4), "wrong response header")
    require(doc_height > 0 and len(response) == HEADER.size + length, "truncated/extra frame")
    pixels = response[HEADER.size:]
    if background is not None:
        require(pixels[:4] == background, "incorrect background RGB byte order")
    require(all(pixels[i] == 0 for i in range(0, len(pixels), 4)), "non-RGB pixel bytes")
    require(len(set(pixels[i:i + 4] for i in range(0, len(pixels), 4))) > 1,
            "render has no visible content")


def main():
    require(len(sys.argv) == 2 and os.path.isabs(sys.argv[1]), "expected absolute child path")
    executable = sys.argv[1]
    html = b"<style>body{background-color:#123456}</style><p>Visible</p>"
    check_frame(executable, html, fragments=True, background=b"\x00\x12\x34\x56")
    # The HTML parser deterministically replaces invalid UTF-8/NUL, rather than rejecting it.
    check_frame(executable, b"\xff\x00<p>Visible</p>")
    large = html + b"<!--" + b"x" * (1024 * 1024 - 128 - len(html) - 7) + b"-->"
    check_frame(executable, large, delayed_tail=b"")
    status, response = exchange(executable, header(length=len(large)) + large, delayed_tail=b"x")
    require(status == 1 and not response, "accepted a delayed trailing byte")
    invalid = [
        ("bad magic", header(magic=b"BAD1") + b"x"),
        ("bad version", header(magic=b"SBR0") + b"x"),
        ("kind", header(kind=2) + b"x"),
        ("zero id", header(ident=0) + b"x"),
        ("zero width", header(width=0) + b"x"),
        ("wide", header(width=1025) + b"x"),
        ("zero height", header(height=0) + b"x"),
        ("tall", header(height=769) + b"x"),
        ("scroll", header(scroll=16 * 1024 * 1024 + 1) + b"x"),
        ("empty body", header(length=0)),
        ("oversize body", header(length=1024 * 1024 + 1) + b"x"),
        ("document height", header(document_height=1) + b"x"),
        ("truncated header", header()[:17]),
        ("truncated body", header(length=3) + b"x"),
        ("trailing bytes", header(length=1) + b"xy"),
    ]
    for label, request in invalid:
        status, response = exchange(executable, request, fragments=True)
        require(status == 1 and not response, label + " did not exit cleanly with rejection")
    print("renderer child protocol passed (3 frames, {} rejected requests)".format(len(invalid) + 1))


if __name__ == "__main__":
    main()

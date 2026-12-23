#!/usr/bin/env python3
"""Run a command against an isolated, scripted loopback HTTPS site.

Usage: https_server.py [--wrong-name] [--viewer] [--check-posts|--check-edited-post] EXECUTABLE [ARGS...]
The child receives PORT CA_PEM before ARGS; --viewer adds --loopback first. Certificates and keys exist only
in a temporary directory for the lifetime of the child; no system trust changes.
Requires an openssl CLI supporting `req -addext`.
"""

import http.server
import shutil
import ssl
import struct
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
from pathlib import Path


INDEX = b"""<!doctype html><html><head><title>Local HTTPS</title>
<link rel="stylesheet" href="theme.css"></head><body>
<h1>Local HTTPS</h1>
<p>A local page served over a trusted connection.</p>
<p><img src="tile.bmp" width="40" height="40" alt="Tile"></p>
<p><a href="/slow">Slow page</a> - wait or cancel this request.</p>
<p><a href="/retry">Retry page</a> - fails once, then succeeds.</p>
</body></html>"""
DEFAULT_REPORT = b"site=Cedar+Point&cover=scattered&intent=send"
EDITED_REPORT = b"site=Lake+%E6%9D%B1%E4%BA%AC&cover=overcast&moon=yes&intent=send"
RECEIPT = b"""<!doctype html><html><head><title>Report received</title><style>
body { background-color:#e9eee9; color:#243c3a; }
header { background-color:#183a3c; color:#f7f4e9; padding:20px; }
h1 { margin:6px 0 2px; }
main { background-color:#f7f5ed; padding:20px; max-width:630px; margin:0 auto; }
a { color:#a14f37; }
@media (max-width:500px) { header, main { padding:12px; } }
</style></head><body>
<header><p>NIGHT ALMANAC / FIELD NOTES</p><h1>Report received</h1></header>
<main><p>The local test server checked your report. No copy was saved.</p>
<p><a href="/form">Return to report</a></p></main></body></html>"""
EMPTY_FORM = b"""<!doctype html><html><head><title>Empty report</title><style>
body { background-color:#e9eee9; color:#243c3a; padding:20px; }</style></head>
<body><h1>Empty report</h1><form action="/empty-report" method="post">
<button id="send">Send empty report</button></form></body></html>"""


def report_form(action):
    """Reuse the local form's styling without echoing submitted data."""
    source = (Path(__file__).resolve().parent.parent / "examples" / "report.html").read_text(encoding="utf-8")
    source = source.replace("Night Almanac / Field Report", "Field report")
    source = source.replace('action="/observations"', 'action="' + action + '"')
    source = source.replace('value="preview"', 'value="send"')
    source = source.replace("Preview report", "Send report")
    source = source.replace("Preview shows the size of your report. Nothing is sent or saved.",
                            "This report is sent to a temporary, controlled local server.")
    if action == "/validate-report":
        source = source.replace('id="where" name="site" value="Cedar Point"',
                                'id="where" name="site" value="" required')
    if action == "/reject-report":
        source = source.replace("</main>", '<p><a href="/retry">Retry page</a></p></main>')
    return source.encode("utf-8")


RECOVERED = b"""<!doctype html><html><head><title>Recovered</title>
<link rel="stylesheet" href="/book/theme.css"></head><body>
<h1>Recovered</h1><p>The page is ready after the temporary error.</p>
<p><a href="/start">Return to start</a></p></body></html>"""


def bitmap():
    """An uncompressed 2x2, 24-bit BMP (rows padded to four bytes)."""
    pixels = bytes((0, 0, 255, 0, 255, 0, 0, 0,
                    255, 0, 0, 255, 255, 255, 0, 0))
    header = struct.pack("<2sIHHI", b"BM", 54 + len(pixels), 0, 0, 54)
    dib = struct.pack("<IiiHHIIiiII", 40, 2, 2, 1, 24, 0, len(pixels), 0, 0, 0, 0)
    return header + dib + pixels


class FixtureServer(http.server.ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True

    def __init__(self, address):
        super().__init__(address, Handler)
        self.retry_count = 0
        self.retry_lock = threading.Lock()
        self.post_lock = threading.Lock()
        self.post_counts = {"default": 0, "edited": 0, "reject": 0, "slow": 0, "empty": 0}
        self.post_errors = 0
        self.validation_requested = False
        self.validation_posts = 0
        self.allow_viewer_posts = False
        self.strict_posts = False


class Handler(http.server.BaseHTTPRequestHandler):
    # HTTP/1.0 lets /large end by connection close without Content-Length.
    protocol_version = "HTTP/1.0"

    def log_message(self, fmt, *args):
        pass

    def respond(self, status, body=b"", content_type="text/html; charset=utf-8", headers=()):
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        for name, value in headers:
            self.send_header(name, value)
        self.end_headers()
        if body:
            self.wfile.write(body)

    def redirect(self, location):
        self.respond(302, headers=(("Location", location),))

    def do_GET(self):
        path = urllib.parse.urlsplit(self.path).path
        try:
            if self.headers.get_all("Authorization"):
                self.respond(403, b"Authorization is not accepted", "text/plain")
            elif path == "/start":
                self.redirect("/book/index.html")
            elif path in ("/form", "/form-reject", "/form-slow"):
                action = {"/form": "/observations", "/form-reject": "/reject-report",
                          "/form-slow": "/slow-report"}[path]
                self.respond(200, report_form(action))
            elif path == "/form-required":
                with self.server.post_lock:
                    self.server.validation_requested = True
                self.respond(200, report_form("/validate-report"))
            elif path == "/form-empty":
                self.respond(200, EMPTY_FORM)
            elif path == "/receipt":
                self.respond(200, RECEIPT)
            elif path == "/book/index.html":
                self.respond(200, INDEX)
            elif path == "/book/theme.css":
                self.respond(200, b"body { background-color: #123456; color: #ffffff; "
                             b"padding: 24px; } h1, p { margin: 0 0 8px; } "
                             b"a { color: #c6e5ff; } img { display: block; }", "text/css")
            elif path == "/book/tile.bmp":
                self.respond(200, bitmap(), "image/bmp")
            elif path == "/slow":
                time.sleep(2)
                self.respond(200, b"<!doctype html><title>Slow</title><p>Slow page</p>")
            elif path == "/retry":
                with self.server.retry_lock:
                    self.server.retry_count += 1
                    first = self.server.retry_count == 1
                if first:
                    self.respond(503, b"Try again")
                else:
                    self.respond(200, RECOVERED)
            elif path == "/large":
                self.send_response(200)
                self.send_header("Content-Type", "text/html")
                self.end_headers()
                for _ in range(17):
                    self.wfile.write(b"x" * 65536)
            elif path == "/wrong-type":
                self.respond(200, b"plain text", "text/plain")
            elif path == "/duplicate-type":
                self.respond(200, b"<!doctype html><title>Ambiguous</title>", "text/html",
                             (("Content-Type", "text/plain"),))
            elif path == "/duplicate-location":
                self.respond(302, headers=(("Location", "/book/index.html"),
                                           ("Location", "/retry")))
            elif path == "/download":
                self.respond(200, b"<!doctype html><title>Download</title>", "text/html",
                             (("Content-Disposition", "attachment; filename=page.html"),))
            elif path == "/encoded":
                self.respond(200, b"not compressed", "text/html", (("Content-Encoding", "gzip"),))
            elif path == "/cookie":
                self.respond(302, headers=(("Location", "/check-cookie"),
                                           ("Set-Cookie", "test=1; Path=/")))
            elif path == "/check-cookie":
                if self.headers.get_all("Cookie"):
                    self.respond(400, b"Cookie was sent", "text/plain")
                else:
                    self.respond(200, b"<!doctype html><title>No cookie</title><p>No cookie</p>")
            elif path == "/loop":
                self.redirect("/loop")
            elif path == "/outside":
                self.redirect("file:///etc/hosts")
            elif path == "/cross":
                self.redirect("https://127.0.0.1:1/test")
            else:
                self.respond(404, b"Not found", "text/plain")
        except (BrokenPipeError, ConnectionResetError, ssl.SSLError):
            # Cancellation is expected for delayed and oversized responses.
            pass


    def do_POST(self):
        # Never log bodies. Record only categories and validation failures.
        path = urllib.parse.urlsplit(self.path).path
        try:
            lengths = self.headers.get_all("Content-Length") or []
            types = self.headers.get_all("Content-Type") or []
            credentials = any(self.headers.get_all(name) for name in
                              ("Authorization", "Proxy-Authorization", "Cookie"))
            digits = len(lengths) == 1 and 0 < len(lengths[0]) <= 6 and all(
                "0" <= c <= "9" for c in lengths[0])
            valid = (self.path == path and digits and len(types) == 1 and
                     types[0].lower() == "application/x-www-form-urlencoded" and
                     not credentials and not self.headers.get_all("Transfer-Encoding"))
            length = int(lengths[0]) if valid else 0
            if length > 65536:
                valid = False
            body = self.rfile.read(length) if valid else b""
            if len(body) != length:
                valid = False
            viewer_body = False
            if valid and self.server.allow_viewer_posts and not self.server.strict_posts:
                try:
                    pairs = urllib.parse.parse_qsl(body.decode("ascii"), keep_blank_values=True,
                                                   strict_parsing=True, encoding="utf-8",
                                                   errors="strict", max_num_fields=32)
                    names = {name for name, _ in pairs}
                    viewer_body = {"site", "cover", "intent"} <= names
                except (UnicodeError, ValueError):
                    viewer_body = False
            category = None
            if valid and path == "/observations":
                if body == DEFAULT_REPORT:
                    category = "default"
                elif body == EDITED_REPORT:
                    category = "edited"
                elif viewer_body:
                    category = "viewer"
            elif valid and path in ("/reject-report", "/slow-report"):
                if body == EDITED_REPORT or (not self.server.strict_posts and
                                             (body == DEFAULT_REPORT or viewer_body)):
                    category = "reject" if path == "/reject-report" else "slow"
            elif valid and path == "/empty-report" and not body:
                category = "empty"
            elif valid and path == "/validate-report" and body == DEFAULT_REPORT:
                category = "validation"
            with self.server.post_lock:
                if category is None:
                    self.server.post_errors += 1
                elif category in self.server.post_counts:
                    self.server.post_counts[category] += 1
                elif category == "validation":
                    self.server.validation_posts += 1
            if category is None:
                self.respond(400, b"Invalid report", "text/plain")
            elif category == "reject":
                self.respond(307, headers=(("Location", "/receipt"),))
            else:
                if category == "slow":
                    time.sleep(2.5)
                self.respond(303, headers=(("Location", "/receipt"),))
        except (BrokenPipeError, ConnectionResetError, ssl.SSLError):
            pass


def generate_certificates(directory, wrong_name=False):
    openssl = shutil.which("openssl")
    if not openssl:
        raise RuntimeError("openssl executable not found")
    ca_key = directory / "ca-key.pem"
    ca_pem = directory / "ca.pem"
    key = directory / "server-key.pem"
    request = directory / "server.csr"
    certificate = directory / "server.pem"
    extensions = directory / "server.ext"
    name = "DNS:localhost" if wrong_name else "IP:127.0.0.1"
    extensions.write_text("basicConstraints=critical,CA:FALSE\n"
                          "subjectAltName=" + name + "\n"
                          "extendedKeyUsage=serverAuth\n"
                          "keyUsage=critical,digitalSignature,keyEncipherment\n"
                          "subjectKeyIdentifier=hash\n"
                          "authorityKeyIdentifier=keyid,issuer\n", encoding="ascii")
    commands = [
        [openssl, "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1",
         "-keyout", str(ca_key), "-out", str(ca_pem), "-subj", "/CN=Temporary Test CA",
         "-addext", "basicConstraints=critical,CA:TRUE",
         "-addext", "keyUsage=critical,keyCertSign,cRLSign",
         "-addext", "subjectKeyIdentifier=hash"],
        [openssl, "req", "-newkey", "rsa:2048", "-nodes", "-keyout", str(key),
         "-out", str(request), "-subj", "/CN=127.0.0.1"],
        [openssl, "x509", "-req", "-in", str(request), "-CA", str(ca_pem),
         "-CAkey", str(ca_key), "-CAcreateserial", "-days", "1", "-out", str(certificate),
         "-extfile", str(extensions)],
    ]
    for command in commands:
        subprocess.run(command, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    return ca_pem, certificate, key


def main(argv):
    wrong_name = False
    viewer = False
    check_posts = False
    check_edited_post = False
    args = list(argv[1:])
    while args and args[0] in ("--wrong-name", "--viewer", "--check-posts", "--check-edited-post"):
        option = args.pop(0)
        if option == "--wrong-name":
            wrong_name = True
        elif option == "--viewer":
            viewer = True
        elif option == "--check-posts":
            check_posts = True
        else:
            check_edited_post = True
    if not args or (check_posts and check_edited_post):
        print("Usage: https_server.py [--wrong-name] [--viewer] "
              "[--check-posts|--check-edited-post] EXECUTABLE [ARGS...]", file=sys.stderr)
        return 2
    with tempfile.TemporaryDirectory(prefix="srvr-https-") as temp:
        ca_pem, certificate, key = generate_certificates(Path(temp), wrong_name)
        server = FixtureServer(("127.0.0.1", 0))
        server.allow_viewer_posts = viewer
        server.strict_posts = check_posts or check_edited_post
        try:
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            context.load_cert_chain(str(certificate), str(key))
            server.socket = context.wrap_socket(server.socket, server_side=True)
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                prefix = [args[0]] + (["--loopback"] if viewer else [])
                result = subprocess.call(prefix + [str(server.server_port), str(ca_pem)] + args[1:])
                if check_posts or check_edited_post:
                    with server.post_lock:
                        expected = {key: int(check_posts or key == "edited")
                                    for key in server.post_counts}
                        if (server.post_errors or server.post_counts != expected or
                                server.validation_posts != int(server.validation_requested)):
                            print("POST fixture count or validation mismatch", file=sys.stderr)
                            result = 1
                return result
            finally:
                server.shutdown()
                thread.join()
        finally:
            server.server_close()


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv))
    except (OSError, RuntimeError, subprocess.CalledProcessError) as exc:
        print("HTTPS fixture failed: {}".format(exc), file=sys.stderr)
        sys.exit(1)

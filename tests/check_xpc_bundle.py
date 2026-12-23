#!/usr/bin/env python3
"""Verify locally generated XPC hosts and their embedded services."""
import os
from pathlib import Path
import plistlib
import re
import subprocess
import sys


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def command(*args):
    result = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                            timeout=20, check=False)
    if result.returncode:
        raise RuntimeError("{} failed: {}".format(args[0], result.stderr.decode("utf-8", "replace")))
    return result


def metadata(bundle, identifier, package, executable):
    with (bundle / "Contents" / "Info.plist").open("rb") as file:
        info = plistlib.load(file)
    require(info.get("CFBundleIdentifier") == identifier, "incorrect bundle identifier")
    require(info.get("CFBundlePackageType") == package, "incorrect bundle package type")
    require(info.get("CFBundleExecutable") == executable, "incorrect bundle executable")
    binary = bundle / "Contents" / "MacOS" / executable
    require(binary.is_file() and os.access(binary, os.X_OK), "missing bundle executable")
    command("/usr/bin/codesign", "--verify", "--strict", str(bundle))
    display = command("/usr/bin/codesign", "-d", "--verbose=2", str(bundle))
    signature = (display.stdout + display.stderr).decode("utf-8", "replace")
    require("Identifier=" + identifier + "\n" in signature, "incorrect signing identifier")
    return info, binary, signature


def libraries(binary):
    output = command("/usr/bin/otool", "-L", str(binary)).stdout.decode("utf-8", "replace")
    return "\n".join(output.splitlines()[1:])  # First line is the executable path.


def check_bundle(host, name):
    identifier = "org.srvros.SrvrBrowser." + name
    service = host / "Contents" / "XPCServices" / "Renderer.xpc"
    host_info, host_binary, _ = metadata(host, identifier, "APPL", name)
    if name in ("SrvrRenderWindow", "RendererWindowTest"):
        require(host_info.get("LSBackgroundOnly") in (None, False),
                "window host must not be background-only")
    info, binary, signature = metadata(service, identifier + ".Renderer", "XPC!", "Renderer")
    if "Signature=" in signature or "flags=" in signature:
        require("Signature=adhoc" in signature or re.search(r"flags=.*\badhoc\b", signature),
                "service signature is not ad hoc")
    settings = info.get("XPCService")
    require(isinstance(settings, dict) and settings.get("ServiceType") == "Application" and
            settings.get("RunLoopType") == "dispatch_main", "incorrect XPC service settings")

    output = command("/usr/bin/codesign", "-d", "--entitlements", "-", "--xml", str(service)).stdout
    require(bool(output), "service signature has no entitlements")
    entitlements = plistlib.loads(output)
    require(isinstance(entitlements, dict) and len(entitlements) == 1 and
            entitlements.get("com.apple.security.app-sandbox") is True,
            "unexpected service entitlements")
    require(not re.search(r"(?:sdl|libcurl|srvr_browser_script)", libraries(binary), re.IGNORECASE),
            "forbidden linked library in service")
    symbols = command("/usr/bin/nm", "-g", str(binary)).stdout.decode("utf-8", "replace")
    require(not re.search(r"\b_?(?:SDL_|curl_|sb_script_)", symbols, re.IGNORECASE),
            "forbidden renderer symbol")
    if name == "SrvrRender":
        require(not re.search(r"(?:sdl|libcurl)", libraries(host_binary), re.IGNORECASE),
                "forbidden linked library in CLI host")
        symbols = command("/usr/bin/nm", "-g", str(host_binary)).stdout.decode("utf-8", "replace")
        require(not re.search(r"\b_?(?:sb_|desk_|SDL_|curl_)", symbols, re.IGNORECASE),
                "forbidden CLI host symbol")
    elif name == "SrvrRenderWindow":
        require(not re.search(r"libcurl", libraries(host_binary), re.IGNORECASE),
                "forbidden linked library in window host")
        symbols = command("/usr/bin/nm", "-g", str(host_binary)).stdout.decode("utf-8", "replace")
        require(not re.search(r"\b_?(?:sb_|curl_|posix_spawn|render_run_measured)", symbols, re.IGNORECASE),
                "forbidden window host symbol")


def main():
    require(len(sys.argv) in (3, 5) and all(os.path.isabs(path) for path in sys.argv[1:]),
            "expected RendererTest.app and SrvrRender.app, optionally SrvrRenderWindow.app and RendererWindowTest.app")
    check_bundle(Path(sys.argv[1]), "RendererTest")
    check_bundle(Path(sys.argv[2]), "SrvrRender")
    if len(sys.argv) == 5:
        check_bundle(Path(sys.argv[3]), "SrvrRenderWindow")
        check_bundle(Path(sys.argv[4]), "RendererWindowTest")
    print("XPC bundles: metadata, signatures, sandbox and dependencies verified")


if __name__ == "__main__":
    main()

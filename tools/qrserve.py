#!/usr/bin/env python3
"""Install the CIA over Wi-Fi: python3 tools/qrserve.py [build/nsmbw3ds.cia]

Serves that one file on the local network and writes build/install-qr.png, for FBI:
Remote Install > Scan QR Code. The address has a random part and nothing else is
served; stop it (Ctrl+C) when done. When the computer changes network, the picture
is drawn again for the new address. Needs macOS, whose CoreImage draws the code.
"""
import http.server
import os
import secrets
import shutil
import socket
import subprocess
import sys
import threading
import time

SWIFT = """
import CoreImage
import AppKit
let a = CommandLine.arguments
let f = CIFilter(name: "CIQRCodeGenerator")!
f.setValue(a[1].data(using: .ascii)!, forKey: "inputMessage")
f.setValue("M", forKey: "inputCorrectionLevel")
let q = f.outputImage!.transformed(by: CGAffineTransform(scaleX: 14, y: 14))
let r = q.extent.insetBy(dx: -56, dy: -56)
let bg = CIImage(color: .white).cropped(to: r)
let c = CIContext().createCGImage(q.composited(over: bg), from: r)!
try! NSBitmapImageRep(cgImage: c).representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: a[2]))
"""


def lan_address():
    """This computer's address on the network it is using, or None when offline."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        try:
            s.connect(("192.0.2.1", 9))   # sends nothing; picks the outgoing interface
        except OSError:
            return None
        return s.getsockname()[0]


def parse_range(text, size):
    """(first, last) of a "bytes=a-b" header, or None for the whole file."""
    if not text or not text.startswith("bytes=") or "," in text:
        return None
    a, _, b = text[6:].partition("-")
    try:
        first, last = (int(a), int(b) if b else size - 1) if a else (size - int(b), size - 1)
    except ValueError:
        return None
    return (max(first, 0), min(last, size - 1)) if first <= last and first < size else None


def handler(path, url_path):
    class H(http.server.BaseHTTPRequestHandler):
        def do_HEAD(self):
            self.reply(False)

        def do_GET(self):
            self.reply(True)

        def reply(self, body):
            if self.path != url_path:
                return self.send_error(404)
            size = os.path.getsize(path)
            rng = parse_range(self.headers.get("Range"), size)
            first, last = rng or (0, size - 1)
            self.send_response(206 if rng else 200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Length", str(last - first + 1))
            self.send_header("Accept-Ranges", "bytes")
            if rng:
                self.send_header("Content-Range", f"bytes {first}-{last}/{size}")
            self.end_headers()
            if not body:
                return
            left, t0 = last - first + 1, time.time()
            with open(path, "rb") as f:
                f.seek(first)
                try:
                    while left:
                        b = f.read(min(left, 1 << 16))
                        self.wfile.write(b)
                        left -= len(b)
                    print(f"sent {last - first + 1} bytes to {self.client_address[0]} in {time.time() - t0:.0f}s", flush=True)
                except (BrokenPipeError, ConnectionResetError):
                    print(f"{self.client_address[0]} stopped with {left} bytes left", flush=True)
    return H


def draw(url, out):
    if not shutil.which("swift"):
        return
    src = out + ".swift"
    with open(src, "w") as f:
        f.write(SWIFT)
    subprocess.run(["swift", src, url, out], check=True)
    os.remove(src)
    print("QR code:", out, flush=True)


def main():
    path = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "build/nsmbw3ds.cia")
    if not os.path.isfile(path):
        sys.exit(f"{path} not found (run make cia)")
    name = f"/{secrets.token_urlsafe(6)}/nsmbw3ds.cia"
    out = os.path.join(os.path.dirname(path), "install-qr.png")
    host = srv = None
    try:
        while True:
            now = lan_address()
            if now and now != host:       # first run, or the computer changed network
                try:
                    new = http.server.ThreadingHTTPServer((now, 0), handler(path, name))
                except OSError:           # the address is not ready yet
                    time.sleep(1)
                    continue
                if srv:
                    srv.shutdown()
                    srv.server_close()
                host, srv = now, new
                threading.Thread(target=srv.serve_forever, daemon=True).start()
                url = f"http://{host}:{srv.server_port}{name}"
                draw(url, out)
                print("serving", url, flush=True)
            time.sleep(2)
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()

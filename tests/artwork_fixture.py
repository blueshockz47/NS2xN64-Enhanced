"""Synthetic PNG artwork and loopback HTTP/SMB servers. No real NAS or ROMs."""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import struct
import subprocess
import sys
import time
import threading
import zlib

def png(rgb=(224, 52, 18), width=640, height=800):
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">2I5B", width, height, 8, 2, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress((b"\0" + bytes(rgb) * width) * height)) + chunk(b"IEND", b""))

target = "/covers/n64/Region%20%26%20Rev/Sample%20%28USA%29.png"
class HTTP(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == target:
            payload = png()
        elif self.path == "/bad.png":
            payload = b"not a PNG"
        elif self.path == "/huge.png":
            payload = b"x" * (2 * 1024 * 1024 + 128)
        elif self.path == "/redirect.png":
            self.send_response(302)
            self.send_header("Location", target)
            self.end_headers()
            return
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Type","image/png")
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        try:
            self.wfile.write(payload)
        except (BrokenPipeError, ConnectionResetError):
            pass
    def log_message(self, *_):
        pass

if __name__ == "__main__":
    root = Path(sys.argv[2]).resolve()
    root.mkdir(exist_ok=True,parents=True)
    (root / "reference.png").write_bytes(png())
    (root / "alternate.png").write_bytes(png((21,190,103)))
    (root / "oversize.png").write_bytes(png(width=2049,height=1))
    with ThreadingHTTPServer(("127.0.0.1",0),HTTP) as http:
        t = threading.Thread(target=http.serve_forever,daemon=True)
        t.start()
        try:
            subprocess.run([sys.argv[1],str(root),f"http://127.0.0.1:{http.server_port}",*sys.argv[3:]],check=True)
        finally:
            http.shutdown()

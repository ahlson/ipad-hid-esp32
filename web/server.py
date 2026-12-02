#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
iPad HID Web Controller - local bridge server.

Browser (H5 page) -> this HTTP server (localhost:8765) -> ESP32 TCP :8888 -> USB HID -> iPad.

No third-party dependencies. Uses only Python standard library.
Run:  python server.py
Then open: http://127.0.0.1:8765/
"""

import json
import os
import socket
import threading
import time
from http.server import ThreadingHTTPServer, BaseHTTPRequestHandler
from urllib.parse import urlparse

# index.html lives next to this script (works from any directory / repo clone)
BASE_DIR = os.path.dirname(os.path.abspath(__file__))

# Default ESP32 LAN endpoint (can be changed from the page at runtime)
DEFAULT_HOST = "192.168.2.230"
DEFAULT_PORT = 8888
HTTP_PORT = 8765


class EspClient:
    """Persistent, lock-serialized TCP client to the ESP32 command server."""

    def __init__(self):
        self.host = DEFAULT_HOST
        self.port = DEFAULT_PORT
        self._sock = None
        self._lock = threading.Lock()
        self._buf = b""
        self.reconnect_count = 0

    def set_endpoint(self, host, port):
        with self._lock:
            if host == self.host and port == self.port and self._sock:
                return
            self.host = host
            self.port = int(port)
            self._close_socket()

    def _close_socket(self):
        if self._sock:
            try:
                self._sock.close()
            except OSError:
                pass
            self._sock = None
        self._buf = b""

    def _connect(self):
        self._close_socket()
        s = socket.create_connection((self.host, self.port), timeout=2.0)
        s.settimeout(2.0)
        self._sock = s
        self._buf = b""
        self.reconnect_count += 1
        return s

    def command(self, cmd):
        """Send one line command, return the reply string (without newline)."""
        with self._lock:
            line = cmd.strip()
            if not line:
                return "ERR empty command"
            # Prevent accidental dangerous commands from the web layer.
            low = line.upper()
            if any(bad in low for bad in ("ERASE", "EFUSE", "REBOOT", "RESTART")):
                return "ERR blocked command"

            last_err = None
            for attempt in range(2):
                try:
                    if self._sock is None:
                        self._connect()
                    self._sock.sendall((line + "\n").encode("utf-8"))
                    # Read until newline (ESP32 replies one line per command).
                    while b"\n" not in self._buf:
                        chunk = self._sock.recv(4096)
                        if not chunk:
                            raise ConnectionError("esp32 closed connection")
                        self._buf += chunk
                    raw, self._buf = self._buf.split(b"\n", 1)
                    return raw.decode("utf-8", errors="replace").strip()
                except Exception as e:
                    last_err = e
                    self._close_socket()
                    time.sleep(0.05)
            return "ERR " + str(last_err)

    def ping(self):
        return self.command("PING")


esp = EspClient()


class Handler(BaseHTTPRequestHandler):
    server_version = "iPadHIDWeb/1.0"

    def log_message(self, fmt, *args):
        # Keep console readable; log only errors and commands.
        if "/cmd" in (self.path or ""):
            pass

    def _cors_headers(self):
        # Allow the page to be served from Cloudflare Pages / any origin while
        # the API stays on the user's localhost bridge.
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")

    def _send_json(self, obj, status=200):
        body = json.dumps(obj, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self._cors_headers()
        self.end_headers()
        self.wfile.write(body)

    def do_OPTIONS(self):
        # CORS preflight for cross-origin fetch from the Cloudflare-hosted page.
        self.send_response(204)
        self._cors_headers()
        self.end_headers()

    def _send_file(self, path, content_type):
        try:
            with open(path, "rb") as f:
                data = f.read()
        except OSError:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        path = urlparse(self.path).path
        if path in ("/", "/index.html"):
            self._send_file(
                os.path.join(BASE_DIR, "index.html"),
                "text/html; charset=utf-8",
            )
        elif path == "/health":
            reply = esp.ping()
            self._send_json(
                {
                    "ok": reply.startswith("PONG"),
                    "reply": reply,
                    "host": esp.host,
                    "port": esp.port,
                    "reconnects": esp.reconnect_count,
                }
            )
        else:
            self.send_error(404)

    def do_POST(self):
        path = urlparse(self.path).path
        length = int(self.headers.get("Content-Length", "0"))
        raw = self.rfile.read(length) if length else b"{}"
        try:
            data = json.loads(raw.decode("utf-8"))
        except Exception:
            self._send_json({"ok": False, "reply": "ERR bad json"}, 400)
            return

        if path == "/endpoint":
            host = str(data.get("host", esp.host)).strip()
            port = int(data.get("port", esp.port))
            esp.set_endpoint(host, port)
            self._send_json({"ok": True, "host": esp.host, "port": esp.port})
            return

        if path == "/cmd":
            cmd = str(data.get("cmd", ""))
            reply = esp.command(cmd)
            print("CMD %-28s -> %s" % (cmd[:28], reply))
            self._send_json({"ok": reply.startswith("OK") or reply.startswith("PONG"), "reply": reply})
            return

        self.send_error(404)


def main():
    server = ThreadingHTTPServer(("127.0.0.1", HTTP_PORT), Handler)
    print("=" * 60)
    print("iPad HID Web Controller")
    print("Open in browser: http://127.0.0.1:%d/" % HTTP_PORT)
    print("ESP32 endpoint: %s:%d" % (esp.host, esp.port))
    print("Press Ctrl+C to stop.")
    print("=" * 60)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopped.")
    finally:
        server.server_close()
        esp._close_socket()


if __name__ == "__main__":
    main()

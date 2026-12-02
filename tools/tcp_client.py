#!/usr/bin/env python3
"""Minimal TCP client for the ESP32-S3 iPad HID controller.

Examples (run with the ESP-IDF Python):
  python tools/tcp_client.py 192.168.1.50 PING
  python tools/tcp_client.py 192.168.1.50 "MOVE 20 -10"
  python tools/tcp_client.py 192.168.1.50 "CLICK left 2"
  python tools/tcp_client.py 192.168.1.50 "TYPE hello"
  python tools/tcp_client.py 192.168.1.50 "KEY CTRL+C"
  python tools/tcp_client.py 192.168.1.50 "DRAG 100 0 10"
  python tools/tcp_client.py 192.168.1.50 --batch "MOVE 10 0; CLICK; TYPE hi"
"""
import argparse
import socket
import sys

DEFAULT_PORT = 8888


def send_commands(host: str, port: int, commands: list[str]) -> int:
    try:
        with socket.create_connection((host, port), timeout=5) as sock:
            sock.settimeout(5)
            for cmd in commands:
                cmd = cmd.strip()
                if not cmd:
                    continue
                payload = (cmd + "\n").encode("utf-8")
                sock.sendall(payload)
                chunks = []
                while True:
                    data = sock.recv(4096)
                    if not data:
                        break
                    chunks.append(data)
                    if b"\n" in data:
                        break
                reply = b"".join(chunks).decode("utf-8", errors="replace").strip()
                print(f"{cmd} -> {reply}")
            return 0
    except OSError as exc:
        print(f"TCP error: {exc}", file=sys.stderr)
        return 1


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", help="ESP32 IP address")
    parser.add_argument("commands", nargs="+", help="HID command(s)")
    parser.add_argument("-p", "--port", type=int, default=DEFAULT_PORT)
    parser.add_argument("--batch", action="store_true",
                        help="treat each argument as semicolon-separated commands")
    args = parser.parse_args()

    commands = []
    for item in args.commands:
        if args.batch:
            commands.extend(part for part in item.split(";") if part.strip())
        else:
            commands.append(item)
    return send_commands(args.host, args.port, commands)


if __name__ == "__main__":
    raise SystemExit(main())

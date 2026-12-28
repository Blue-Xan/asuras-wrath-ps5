#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Usage: title_log_client.py <console ip> [output file]"""
import socket
import sys
import time

PORT = 9099


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    host = sys.argv[1]
    path = sys.argv[2] if len(sys.argv) > 2 else time.strftime("asura-%Y%m%d-%H%M%S.log")
    print(f"waiting for {host}:{PORT}; launch the title now")
    deadline = time.time() + 600
    while True:
        try:
            link = socket.create_connection((host, PORT), timeout=2)
            break
        except OSError:
            if time.time() > deadline:
                raise SystemExit("gave up after 10 minutes")
            time.sleep(0.5)
    link.settimeout(None)
    print(f"connected; saving to {path}")
    with open(path, "wb") as out:
        while True:
            try:
                data = link.recv(65536)
            except OSError as error:
                print(f"\nconnection lost: {error}")
                break
            if not data:
                print("\nthe title closed the connection")
                break
            out.write(data)
            out.flush()
            sys.stdout.write(data.decode("utf-8", "replace"))
            sys.stdout.flush()


main()

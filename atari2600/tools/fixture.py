#!/usr/bin/env python3
"""fixture.py -- the far end for NetCat's headless tests (from netcat/nes).

Listens on 127.0.0.1:PORT and, for each connection, plays the given files
in order (raw bytes: ANSI escapes and all). With --echo it also sends back
whatever arrives, the way a remote shell's line discipline would. Every byte
received is appended to --log, so a test can check what the terminal sent:
keys, arrow sequences, DSR/DA answers. After --hold seconds it hangs up.

    fixture.py [--port 2323] [--log FILE] [--hold SECS] [--echo] FILE...

A file named "-" is a pause of half a second, for tests that look at the
screen between two parts.
"""

import argparse
import socket
import sys
import threading
import time


def serve(conn, files, log, hold, echo_on):
    conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    stop = threading.Event()

    def echo():
        conn.settimeout(0.2)
        while not stop.is_set():
            try:
                got = conn.recv(4096)
            except socket.timeout:
                continue
            except OSError:
                return
            if not got:
                return
            if log:
                with open(log, "ab") as out:
                    out.write(got)
            if not echo_on:
                continue
            try:
                conn.sendall(got)
            except OSError:
                return

    reader = threading.Thread(target=echo, daemon=True)
    reader.start()
    for name in files:
        if name == "-":
            time.sleep(0.5)
            continue
        with open(name, "rb") as src:
            data = src.read()
        conn.sendall(data)
    time.sleep(hold)
    stop.set()
    conn.close()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", type=int, default=2323)
    parser.add_argument("--log")
    parser.add_argument("--hold", type=float, default=3600)
    parser.add_argument("--echo", action="store_true")
    parser.add_argument("files", nargs="*")
    args = parser.parse_args()
    listener = socket.socket()
    listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    listener.bind(("127.0.0.1", args.port))
    listener.listen(4)
    print("fixture: listening on %d" % args.port, file=sys.stderr, flush=True)
    while True:
        conn, _peer = listener.accept()
        threading.Thread(target=serve, args=(conn, args.files, args.log, args.hold, args.echo),
                         daemon=True).start()


if __name__ == "__main__":
    main()

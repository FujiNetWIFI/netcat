#!/usr/bin/env python3
"""sshfar.py [--port 2323] [--log FILE] -- an SSH server for NetCat's rig
(tools/osi/rig/rig.sh's "ssh" far end): it lets in the user "netcat" with
the password "c1p-secret" only, then writes what the client asked for on
its pty and echoes what it types, the way a shell's line discipline
would:

    login netcat
    term vt100 80x24
    $

Every attempt to log in and every byte typed go to --log. Needs paramiko
(pip install paramiko); the host key is made at the start.
"""
import argparse
import socket
import threading

import paramiko

USER, PASSWORD = "netcat", "c1p-secret"


class Server(paramiko.ServerInterface):
    def __init__(self, log):
        self.log = log
        self.term = "?"
        self.size = "?"
        self.ready = threading.Event()

    def note(self, text):
        if self.log:
            with open(self.log, "ab") as out:
                out.write(text if isinstance(text, bytes) else text.encode())

    def check_auth_password(self, username, password):
        self.note("auth %s %s\n" % (username, password))
        if username == USER and password == PASSWORD:
            return paramiko.AUTH_SUCCESSFUL
        return paramiko.AUTH_FAILED

    def get_allowed_auths(self, username):
        return "password"

    def check_channel_request(self, kind, chanid):
        return paramiko.OPEN_SUCCEEDED if kind == "session" else \
            paramiko.OPEN_FAILED_ADMINISTRATIVELY_PROHIBITED

    def check_channel_pty_request(self, channel, term, width, height, pixelwidth,
                                  pixelheight, modes):
        self.term = term.decode() if isinstance(term, bytes) else term
        self.size = "%dx%d" % (width, height)
        return True

    def check_channel_shell_request(self, channel):
        self.ready.set()
        return True


def serve(conn, key, log):
    transport = paramiko.Transport(conn)
    transport.add_server_key(key)
    server = Server(log)
    try:
        transport.start_server(server=server)
        chan = transport.accept(30)
        if chan is None:
            return
        server.ready.wait(10)
        server.note("pty %s %s\n" % (server.term, server.size))
        chan.send("login %s\r\nterm %s %s\r\n$ " % (USER, server.term, server.size))
        while True:
            data = chan.recv(256)
            if not data:
                break
            server.note(data)
            chan.send(data.replace(b"\r", b"\r\n"))
    except (EOFError, OSError, paramiko.SSHException):
        pass
    finally:
        transport.close()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", type=int, default=2323)
    parser.add_argument("--log")
    args = parser.parse_args()
    key = paramiko.RSAKey.generate(2048)
    listener = socket.socket()
    listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    listener.bind(("127.0.0.1", args.port))
    listener.listen(4)
    while True:
        conn, _peer = listener.accept()
        threading.Thread(target=serve, args=(conn, key, args.log), daemon=True).start()


if __name__ == "__main__":
    main()

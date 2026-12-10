#!/usr/bin/env python3
# Test server for netsocket. A connection's first 4 bytes pick what it does: ECHO echoes all
# that follows, QUIT is closed at once, DIAL followed by "<port>\n" connects to 127.0.0.1:<port>,
# sends "hi from server" and closes.
import socket, socketserver, sys

class Handler(socketserver.BaseRequestHandler):
    def handle(self):
        mode = b""
        while len(mode) < 4:
            chunk = self.request.recv(4 - len(mode))
            if not chunk:
                return
            mode += chunk
        if mode == b"ECHO":
            while True:
                data = self.request.recv(65536)
                if not data:
                    return
                self.request.sendall(data)
        elif mode == b"DIAL":
            line = b""
            while not line.endswith(b"\n"):
                chunk = self.request.recv(1)
                if not chunk:
                    return
                line += chunk
            with socket.create_connection(("127.0.0.1", int(line)), timeout=10) as s:
                s.sendall(b"hi from server")
            self.request.sendall(b"OK")
        # QUIT and anything else: close

class Server(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True

Server(("127.0.0.1", int(sys.argv[1]) if len(sys.argv) > 1 else 8123), Handler).serve_forever()

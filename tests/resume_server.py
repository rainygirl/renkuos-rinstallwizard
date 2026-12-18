"""A local HTTP server for tests/http_resume_test.cpp: serves one test file
in ways a real server might, including cutting the connection in the middle
of the body. Prints its port on the first line, then serves until stdin
closes. Run by run-host-tests.sh.

Paths (each counts its own requests; "first" means the first request to it):
  /ranged       Range and If-Range (strong ETag); the first answer is cut
                off a third of the way in (connection reset).
  /ranged2      the same, cut on the first two requests.
  /norange      ignores Range (always the whole file, Accept-Ranges: none);
                the first answer is cut off.
  /changed      the first answer is cut off; later the file has a new ETag
                and other bytes, so If-Range does not match: whole new file.
  /bad206       the first answer is cut off; then 206 with a wrong start.
  /chunked      chunked transfer, no length; the first answer is cut off.
  /nolength     no Content-Length, plain close at the end; the first answer
                is reset in the middle.
  /weak         a weak ETag (W/"..."), so Last-Modified is the validator.
  /missing      404.
"""
import socket
import socketserver
import sys
import threading

SIZE = 300000
DATA = bytes((i * 7 + i // 251) % 256 for i in range(SIZE))
OTHER = bytes((i * 13 + 5) % 256 for i in range(SIZE))
ETAG = '"riw-test-1"'
LAST_MODIFIED = "Mon, 14 Dec 2026 06:59:39 GMT"

counts = {}
lock = threading.Lock()
log = []


def reset(sock):
    # SO_LINGER 0: close() sends RST, as a dropped connection looks.
    import struct
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
    sock.close()


class Handler(socketserver.BaseRequestHandler):
    def handle(self):
        sock = self.request
        raw = b""
        while b"\r\n\r\n" not in raw:
            piece = sock.recv(4096)
            if not piece:
                return
            raw += piece
        lines = raw.split(b"\r\n\r\n")[0].decode().split("\r\n")
        path = lines[0].split(" ")[1]
        headers = {}
        for line in lines[1:]:
            name, _, value = line.partition(":")
            headers[name.strip().lower()] = value.strip()
        with lock:
            n = counts.get(path, 0) + 1
            counts[path] = n
            log.append("%s #%d range=%s if-range=%s" % (
                path, n, headers.get("range", "-"), headers.get("if-range", "-")))

        def send_head(status, fields):
            text = "HTTP/1.1 %s\r\n" % status
            for k, v in fields:
                text += "%s: %s\r\n" % (k, v)
            sock.sendall((text + "Connection: close\r\n\r\n").encode())

        def ranged(data, etag, cut_requests, ranges=True, wrong_start=False):
            start = 0
            r = headers.get("range")
            if ranges and r and r.startswith("bytes=") and r.endswith("-"):
                want = int(r[6:-1])
                ifr = headers.get("if-range")
                if ifr is None or ifr == etag or ifr == LAST_MODIFIED:
                    start = want
            if start >= len(data) and start > 0:
                send_head("416 Range Not Satisfiable",
                          [("Content-Range", "bytes */%d" % len(data))])
                return
            fields = [("Content-Length", str(len(data) - start)),
                      ("Last-Modified", LAST_MODIFIED)]
            if etag:
                fields.append(("ETag", etag))
            fields.append(("Accept-Ranges", "bytes" if ranges else "none"))
            if start > 0 or wrong_start:
                shown = start + 1000 if wrong_start else start
                fields.append(("Content-Range", "bytes %d-%d/%d"
                               % (shown, len(data) - 1, len(data))))
                send_head("206 Partial Content", fields)
            else:
                send_head("200 OK", fields)
            body = data[start:]
            if n <= cut_requests:
                sock.sendall(body[: len(body) // 3])
                reset(sock)
                return
            sock.sendall(body)

        if path == "/ranged":
            ranged(DATA, ETAG, 1)
        elif path == "/ranged2":
            ranged(DATA, ETAG, 2)
        elif path == "/norange":
            ranged(DATA, ETAG, 1, ranges=False)
        elif path == "/changed":
            if n == 1:
                ranged(OTHER, '"riw-test-old"', 1)
            else:
                ranged(DATA, ETAG, 0)
        elif path == "/bad206":
            ranged(DATA, ETAG, 1, wrong_start=n == 2)
        elif path == "/weak":
            ranged(DATA, 'W/"weak"', 1)
        elif path == "/chunked":
            send_head("200 OK", [("Transfer-Encoding", "chunked")])
            out = b""
            for i in range(0, SIZE, 10000):
                piece = DATA[i:i + 10000]
                out += b"%x\r\n" % len(piece) + piece + b"\r\n"
            out += b"0\r\n\r\n"
            if n == 1:
                sock.sendall(out[: len(out) // 2])
                reset(sock)
                return
            sock.sendall(out)
        elif path == "/nolength":
            send_head("200 OK", [])
            if n == 1:
                sock.sendall(DATA[: SIZE // 2])
                reset(sock)
                return
            sock.sendall(DATA)
        else:
            send_head("404 Not Found", [("Content-Length", "0")])


class Server(socketserver.ThreadingTCPServer):
    daemon_threads = True
    allow_reuse_address = True


def main():
    server = Server(("127.0.0.1", 0), Handler)
    print(server.server_address[1], flush=True)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    sys.stdin.read()
    if len(sys.argv) > 1:
        with open(sys.argv[1], "w") as f:
            f.write("\n".join(log) + "\n")


if __name__ == "__main__":
    main()

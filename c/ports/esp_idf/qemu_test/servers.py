import http.server
import socket
import socketserver
import ssl
import struct
import threading
import time

HOST = "127.0.0.1"
BOARDS_VIEW_OF_HOST = bytes([10, 0, 2, 2])
DNS_PORT = 53
NTP_PORT = 123
A_RECORD = 1
NO_SUCH_NAME = 0x8183
FOUND = 0x8180
SECONDS_1900_TO_1970 = 2208988800
BIG = 200000


class Udp:
    def __init__(self, port):
        self.socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.socket.bind((HOST, port))
        self.thread = threading.Thread(target=self._serve, daemon=True)
        self.thread.start()

    def _serve(self):
        while True:
            data, sender = self.socket.recvfrom(1024)
            if not data:
                return
            for reply in self.replies(data):
                self.socket.sendto(reply, sender)

    def close(self):
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as waker:
            waker.sendto(b"", self.socket.getsockname())
        self.thread.join()
        self.socket.close()


class Dns(Udp):
    def __init__(self):
        super().__init__(DNS_PORT)

    def replies(self, data):
        end = 12
        labels = []
        while data[end]:
            labels.append(data[end + 1:end + 1 + data[end]].decode())
            end += data[end] + 1
        question = data[12:end + 5]
        kind = struct.unpack("!H", data[end + 1:end + 3])[0]
        if labels[0] == "nowhere":
            return [data[:2] + struct.pack("!HHHHH", NO_SUCH_NAME, 1, 0, 0, 0) + question]
        if kind != A_RECORD:
            return [data[:2] + struct.pack("!HHHHH", FOUND, 1, 0, 0, 0) + question]
        answer = struct.pack("!HHHIH", 0xC00C, A_RECORD, 1, 1, 4) + BOARDS_VIEW_OF_HOST
        return [data[:2] + struct.pack("!HHHHH", FOUND, 1, 1, 0, 0) + question + answer]


class Ntp(Udp):
    def __init__(self, unix_seconds):
        self.unix_seconds = unix_seconds
        self.lose = 0
        self.forge = False
        self.asked = 0
        super().__init__(NTP_PORT)

    def packet(self, echo, unix_seconds):
        sent = struct.pack("!II", (unix_seconds + SECONDS_1900_TO_1970) & 0xFFFFFFFF, 0)
        return bytes([0x24, 2, 0, 0]) + bytes(20) + echo + sent + sent

    def replies(self, data):
        self.asked += 1
        if self.asked <= self.lose:
            return []
        real = self.packet(data[40:48], self.unix_seconds)
        if self.forge:
            return [self.packet(bytes(8), 1), real]
        return [real]


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *_):
        pass

    def answer(self, code, body, **headers):
        self.send_response(code)
        self.send_header("Content-Length", str(len(body)))
        for name, value in headers.items():
            self.send_header(name.replace("_", "-"), value)
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path in self.server.files:
            self.answer(200, self.server.files[self.path])
        elif self.path == "/redirect":
            self.answer(302, b"", Location="/hello")
        elif self.path == "/big":
            self.answer(200, b"x" * BIG)
        elif self.path == "/silent":
            time.sleep(8)
        elif self.path == "/chunked":
            self.send_response(200)
            self.send_header("Transfer-Encoding", "chunked")
            self.end_headers()
            self.wfile.write(b"4\r\nin t\r\n5\r\nwo go\r\n0\r\n\r\n")
        else:
            self.answer(200, b"hello", X_Note="noted")

    def do_POST(self):
        body = self.rfile.read(int(self.headers["Content-Length"]))
        self.answer(201, self.headers["X-From"].encode() + b" " + body)


class Https(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True

    def __init__(self, certs, chain):
        super().__init__((HOST, 0), Handler)
        self.files = {}
        self.context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        self.context.load_cert_chain(certs / (chain + "-host.pem"), certs / (chain + "-host.key"))
        threading.Thread(target=self.serve_forever, daemon=True).start()

    def finish_request(self, request, client_address):
        request.settimeout(20)
        try:
            with self.context.wrap_socket(request, server_side=True) as secured:
                super().finish_request(secured, client_address)
        except OSError:
            pass

    def url(self, path, host="device.test"):
        return "https://%s:%d%s" % (host, self.server_address[1], path)

    def close(self):
        self.shutdown()
        self.server_close()


class Silent:
    def __init__(self):
        self.socket = socket.socket()
        self.socket.bind((HOST, 0))
        self.socket.listen()

    def url(self):
        return "https://device.test:%d/" % self.socket.getsockname()[1]

    def close(self):
        self.socket.close()

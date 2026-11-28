#!/usr/bin/env python3
# scripts/privacy_test.py — verifies per-seat hand privacy (#25).
# Connect four players + one spectator, then check that each deal_part only
# contains that client's own cards and that a client cannot act for another seat.
import base64, json, os, socket, struct, sys

HOST = "127.0.0.1"
PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8080


class Client:
    def __init__(self):
        self.s = socket.create_connection((HOST, PORT), timeout=5)
        key = base64.b64encode(os.urandom(16)).decode()
        req = (f"GET /ws HTTP/1.1\r\nHost: {HOST}:{PORT}\r\n"
               "Upgrade: websocket\r\nConnection: Upgrade\r\n"
               f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n")
        self.s.sendall(req.encode())
        resp = b""
        while b"\r\n\r\n" not in resp:
            chunk = self.s.recv(4096)
            if not chunk:
                raise RuntimeError("closed during handshake")
            resp += chunk
        assert " 101 " in resp.split(b"\r\n")[0].decode()
        self.pending = resp[resp.find(b"\r\n\r\n") + 4:]

    def send_text(self, obj):
        payload = json.dumps(obj).encode()
        mask = os.urandom(4)
        n = len(payload)
        header = bytearray([0x81])
        if n < 126:
            header.append(0x80 | n)
        elif n < 65536:
            header.append(0x80 | 126); header += struct.pack(">H", n)
        else:
            header.append(0x80 | 127); header += struct.pack(">Q", n)
        masked = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
        self.s.sendall(bytes(header) + mask + masked)

    def _exact(self, n):
        buf = self.pending[:n]
        self.pending = self.pending[n:]
        while len(buf) < n:
            chunk = self.s.recv(n - len(buf))
            if not chunk:
                raise RuntimeError("connection closed")
            buf += chunk
        return buf

    def recv_text(self):
        # #41: the host now sends proactive ping frames; answer them and keep
        # looking for the next JSON text frame instead of parsing the ping.
        while True:
            hdr = self._exact(2)
            opcode = hdr[0] & 0x0F
            n = hdr[1] & 0x7F
            if n == 126:
                n = struct.unpack(">H", self._exact(2))[0]
            elif n == 127:
                n = struct.unpack(">Q", self._exact(8))[0]
            payload = self._exact(n)
            if opcode == 0x9:  # ping -> masked pong
                mask = os.urandom(4)
                masked = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
                self.s.sendall(bytes([0x8A, 0x80 | len(payload)]) + mask + masked)
                continue
            if opcode == 0xA:  # pong
                continue
            return json.loads(payload.decode())

    def drain(self, seconds=0.35):
        out = []
        self.s.settimeout(seconds)
        try:
            while True:
                out.append(self.recv_text())
        except socket.timeout:
            pass
        finally:
            self.s.settimeout(5)
        return out

    def close(self):
        self.s.close()


def deals(messages):
    return [m for m in messages if m["type"] == "deal_part"]


def main():
    clients = [Client() for _ in range(5)]   # seats 0..3 + one spectator
    try:
        for i, c in enumerate(clients):
            welcome = c.recv_text()
            assert welcome["type"] == "welcome", welcome
            expected = i if i < 4 else -1
            assert welcome["seat"] == expected, (i, welcome)
            c.drain(0.1)                      # drop the `seats` broadcasts
        print("[ok] four seats claimed, fifth client is a spectator")

        clients[0].send_text({"type": "start_game"})
        first = [c.drain() for c in clients]
        hands = {}
        for i, msgs in enumerate(first):
            ds = deals(msgs)
            if i < 4:
                assert len(ds) == 1 and ds[0]["seat"] == i, (i, ds)
                assert ds[0]["counts"] == [5, 5, 5, 5], ds[0]
                hands[i] = {card["id"] for card in ds[0]["you"]}
                assert len(hands[i]) == 5
            else:
                assert not ds, f"spectator received a deal: {ds}"
        assert len(set().union(*hands.values())) == 20, "first deals overlap"
        print("[ok] 5-card deal is private to each seat; spectator sees no hand")

        clients[1].send_text({"type": "pick_trump", "suit": "S"})
        assert clients[1].recv_text()["type"] == "error"
        clients[1].send_text({"type": "play_card", "card": "S2"})
        assert clients[1].recv_text()["type"] == "error"
        print("[ok] a client cannot pick or play for another seat")

        clients[0].send_text({"type": "pick_trump", "suit": "H"})
        second = [c.drain() for c in clients]
        full = {}
        for i, msgs in enumerate(second):
            ds = deals(msgs)
            if i < 4:
                assert len(ds) == 1 and ds[0]["seat"] == i, (i, ds)
                full[i] = {card["id"] for card in ds[0]["you"]}
                assert len(full[i]) == 13
                assert hands[i] <= full[i], "the 8 new cards are missing"
            else:
                assert not ds, f"spectator received a deal: {ds}"
        assert len(set().union(*full.values())) == 52, "full deals overlap"
        print("[ok] 13-card deal: all 52 cards split, no seat sees another's hand")
        print("PASS")
    finally:
        for c in clients:
            c.close()


if __name__ == "__main__":
    main()

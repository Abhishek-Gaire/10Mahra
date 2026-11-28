#!/usr/bin/env python3
# scripts/smoke_test.py — plays several rounds of "10" (10 Mahra) against the server.
import base64, hashlib, json, os, random, socket, struct, sys

HOST = "127.0.0.1"
PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 8080
SUIT_LETTER = {"♠": "S", "♥": "H", "♦": "D", "♣": "C"}  # card.hpp emits UTF-8 glyphs
PENDING = b""  # bytes read past the HTTP header (may include WS frames)


def ws_connect():
    global PENDING
    s = socket.create_connection((HOST, PORT), timeout=5)
    key = base64.b64encode(os.urandom(16)).decode()
    req = (f"GET /ws HTTP/1.1\r\nHost: {HOST}:{PORT}\r\n"
           "Upgrade: websocket\r\nConnection: Upgrade\r\n"
           f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n")
    s.sendall(req.encode())
    resp = b""
    while b"\r\n\r\n" not in resp:
        chunk = s.recv(4096)
        if not chunk:
            raise RuntimeError("closed during handshake")
        resp += chunk
    status = resp.split(b"\r\n")[0].decode()
    assert " 101 " in status, f"handshake failed: {status}"
    # verify the accept key (SHA-1 + base64, same as the server side)
    accept = next(l.split(b": ", 1)[1].decode() for l in resp.split(b"\r\n")
                  if l.lower().startswith(b"sec-websocket-accept:"))
    expected = base64.b64encode(hashlib.sha1(
        (key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()).decode()
    assert accept == expected, "bad Sec-WebSocket-Accept"
    # The server may send `welcome` in the same TCP segment as the handshake
    # response; keep those bytes instead of throwing them away.
    PENDING = resp[resp.find(b"\r\n\r\n") + 4:]
    return s


def recv_exact(s, n):
    global PENDING
    buf = PENDING[:n]
    PENDING = PENDING[n:]
    while len(buf) < n:
        chunk = s.recv(n - len(buf))
        if not chunk:
            raise RuntimeError("connection closed")
        buf += chunk
    return buf


def send_text(s, obj):
    payload = json.dumps(obj, ensure_ascii=False).encode()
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
    s.sendall(bytes(header) + mask + masked)


def recv_text(s):
    hdr = recv_exact(s, 2)
    opcode = hdr[0] & 0x0F
    n = hdr[1] & 0x7F
    if n == 126:
        n = struct.unpack(">H", recv_exact(s, 2))[0]
    elif n == 127:
        n = struct.unpack(">Q", recv_exact(s, 8))[0]
    payload = recv_exact(s, n) if n else b""
    if opcode == 9:          # ping -> pong (client frames must be masked)
        mask = os.urandom(4)
        s.sendall(bytes([0x8A, 0x80 | len(payload)]) + mask +
                  bytes(b ^ mask[i % 4] for i, b in enumerate(payload)))
        return recv_text(s)
    assert opcode in (0x1, 0x2, 0xA), f"unexpected opcode {opcode}"
    return json.loads(payload.decode() or "null")


def recv_until_type(s, wanted):
    """Skip leftover events (e.g. a reconnect deal) until `wanted` arrives."""
    while True:
        msg = recv_text(s)
        if msg["type"] == wanted:
            return msg
        if msg["type"] == "error":
            raise AssertionError(f"unexpected server error: {msg['message']}")


def expect_silence(s, seconds=0.25):
    s.settimeout(seconds)
    try:
        stray = recv_text(s)
    except socket.timeout:
        stray = None
    finally:
        s.settimeout(5)
    return stray


def playable(hand, trick):
    """Client mirror of the rules: follow suit if able; void → anything."""
    if not trick:
        return hand
    led = trick[0][1]["suit"]
    same = [c for c in hand if c["suit"] == led]
    return same if same else hand            # trumping is optional


def main():
    random.seed()
    s = ws_connect()
    assert recv_text(s)["type"] == "welcome"
    print("[ok] handshake + welcome")

    send_text(s, {"type": "set_setting", "key": "speed", "value": "Fast"})
    msg = recv_until_type(s, "settings")
    assert msg["settings"]["speed"] == "Fast"
    print("[ok] settings round-trip")

    send_text(s, {"type": "pick_trump", "suit": "X"})   # invalid suit, not picking
    recv_until_type(s, "error")
    send_text(s, {"type": "play_card", "card": "ZZZ"})  # illegal: not dealt / not playing
    recv_until_type(s, "error")
    print("[ok] invalid trump + illegal card rejected")

    hand, trick = None, []
    tens, team_cards, trick_no = [0, 0], [0, 0], 0
    dealer = 3
    expected_dealer = None

    def verify_round_over(msg):
        nonlocal trick_no
        t = msg["tens"]
        assert len(t) == 2 and sum(t) in (3, 4), f"bad tens: {t}"
        if sum(t) == 3:                 # the 4th ten was never played
            assert trick_no < 13
        assert sum(msg["teamCards"]) == 4 * trick_no, "captured cards don't match tricks"
        # `dealer` on this event is already the dealer for the NEXT round.
        if msg["tie"]:
            assert t == [2, 2] and msg["winnerTeam"] == -1 and msg["reason"] == "tie"
            assert msg["teamCards"][0] == msg["teamCards"][1], "tie needs equal card tallies"
            assert msg["dealer"] == dealer, "tie must keep the same dealer"
        else:
            wt = msg["winnerTeam"]
            assert wt in (0, 1)
            cards = msg["teamCards"]
            if msg["reason"] == "card_count":
                # #41: 2–2 on tens — the side with more captured cards wins.
                assert t == [2, 2] and trick_no == 13
                assert cards[wt] > cards[1 - wt]
                step = 1
            else:
                assert t[wt] >= 3 and t[1 - wt] <= 1
                assert msg["reason"] == ("four_tens" if t[wt] == 4 else "three_tens")
                step = 3 if msg["reason"] == "four_tens" else 1
            assert msg["dealer"] == (dealer + step) % 4, "wrong dealer rotation"
        assert msg["picker"] == (msg["dealer"] + 1) % 4
        return msg

    def drain():
        """Read until a trump pick, our play turn, or the round ends."""
        nonlocal hand, trick, tens, team_cards, trick_no, dealer, expected_dealer
        while True:
            msg = recv_text(s)
            typ = msg["type"]
            if typ == "deal_part":
                hand = msg["you"]
                trick = []
                dealer = msg["dealer"]
                tens = msg.get("tens", [0, 0])
                if expected_dealer is not None:
                    assert dealer == expected_dealer, \
                        f"dealer rotation: got {dealer}, expected {expected_dealer}"
                    expected_dealer = None
                assert msg["picker"] == (dealer + 1) % 4, "picker is not dealer+1"
                if msg["phase"] == "trump_pick" and msg["picker"] == 0:
                    return "pick"           # 5 cards, waiting for our trump
                # 13 cards: AI pick + play_start follow in the same batch
                continue
            elif typ == "trump_picked":
                assert msg["suit"] in SUIT_LETTER.values()
                continue
            elif typ == "play_start":
                assert msg["trump"] in SUIT_LETTER.values()
                if msg["turn"] == 0:
                    return "turn"
                # else an AI leads; wait for its card_played
            elif typ == "card_played":
                if msg["seat"] == 0:
                    hand = [c for c in hand if c["id"] != msg["card"]["id"]]
                trick.append((msg["seat"], msg["card"]))
                if msg.get("turn") == 0:
                    return "turn"
            elif typ == "trick_complete":
                tens = msg["tens"]
                team_cards = msg["teamCards"]
                trick_no = msg["trickNumber"]
                trick = []
                assert 0 <= sum(tens) <= 4, f"impossible tens: {tens}"
                assert sum(team_cards) == 4 * trick_no
                # A final (or deciding) trick may still report `turn: 0`, but
                # round_over follows immediately — do not try to play again.
                if (msg.get("turn") == 0 and trick_no < 13
                        and max(tens) < 3 and len(hand) > 0):
                    return "turn"
            elif typ == "trick_clear":
                trick = []
            elif typ == "round_over":
                verify_round_over(msg)
                expected_dealer = msg["dealer"]   # already rotated by the server
                return "over"
            elif typ == "error":
                raise AssertionError(f"unexpected server error: {msg['message']}")

    def pick_trump():
        suits = {c["suit"] for c in hand}
        suit = next(iter(suits))            # hold the suit we announce
        letter = SUIT_LETTER[suit]
        send_text(s, {"type": "pick_trump", "suit": letter})

    # ---- round 1: dealer East → we are the picker ---------------------
    send_text(s, {"type": "start_game"})
    status = drain()
    assert status == "pick" and len(hand) == 5, \
        f"expected a 5-card trump-pick deal, got {status}/{len(hand or [])} cards"
    print("[ok] two-stage deal: 5 cards then trump selection")
    pick_trump()
    status = drain()
    assert status == "turn" and len(hand) == 13, \
        f"expected full deal + our lead, got {status}/{len(hand or [])} cards"
    print("[ok] trump picked; 8 more cards; picker leads trick 1")

    # out-of-turn pick and next_round during play must be ignored/rejected
    send_text(s, {"type": "pick_trump", "suit": "S"})
    assert recv_text(s)["type"] == "error"
    send_text(s, {"type": "next_round"})
    assert expect_silence(s) is None, "next_round started a round mid-play"
    print("[ok] out-of-turn pick rejected; next_round ignored mid-play")

    rounds = 0
    picks = 1
    while rounds < 6:
        turns = 0
        while status == "turn":
            card = random.choice(playable(hand, trick))
            send_text(s, {"type": "play_card", "card": card["id"]})
            turns += 1
            status = drain()
        assert status == "over", f"expected round over, got {status}"
        rounds += 1
        assert 1 <= turns <= 13
        if rounds >= 6:
            break
        send_text(s, {"type": "next_round"})
        status = drain()
        if status == "pick":
            picks += 1
            assert len(hand) == 5
            pick_trump()
            status = drain()
        assert status == "turn" and len(hand) == 13

    print(f"[ok] {rounds} rounds; {picks} trump picks; tens/captures/rotation verified")

    send_text(s, {"type": "set_setting", "key": "speed", "value": "Normal"})
    assert recv_until_type(s, "settings")["settings"]["speed"] == "Normal"
    print("PASS")


if __name__ == "__main__":
    main()

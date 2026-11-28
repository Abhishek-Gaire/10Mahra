// net/net_util.hpp — base64, SHA-1 and WebSocket frame codec.
#pragma once

#include <cstdint>
#include <string>

namespace nepali {

inline std::string base64Encode(const unsigned char* data, size_t len) {
    static const char* tbl =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    size_t i = 0;
    for (; i + 2 < len; i += 3) {
        unsigned n = (unsigned(data[i]) << 16) | (unsigned(data[i + 1]) << 8) | unsigned(data[i + 2]);
        out += tbl[(n >> 18) & 63]; out += tbl[(n >> 12) & 63];
        out += tbl[(n >> 6) & 63];  out += tbl[n & 63];
    }
    if (i + 1 == len) {
        unsigned n = unsigned(data[i]) << 16;
        out += tbl[(n >> 18) & 63]; out += tbl[(n >> 12) & 63]; out += "==";
    } else if (i + 2 == len) {
        unsigned n = (unsigned(data[i]) << 16) | (unsigned(data[i + 1]) << 8);
        out += tbl[(n >> 18) & 63]; out += tbl[(n >> 12) & 63]; out += tbl[(n >> 6) & 63]; out += "=";
    }
    return out;
}

// Inverse of base64Encode(). Whitespace is ignored and '=' ends the payload;
// used by the generated sound bank to turn embedded base64 back into bytes.
inline std::string base64Decode(const std::string& in) {
    static const char* tbl =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int value[256];
    for (int i = 0; i < 256; ++i) value[i] = -1;
    for (int i = 0; i < 64; ++i) value[static_cast<unsigned char>(tbl[i])] = i;

    std::string out;
    out.reserve(in.size() / 4 * 3);
    unsigned bits = 0;
    int count = 0;
    for (char ch : in) {
        if (ch == '=') break;
        if (ch == '\r' || ch == '\n' || ch == ' ' || ch == '\t') continue;
        const int v = value[static_cast<unsigned char>(ch)];
        if (v < 0) continue;
        bits = (bits << 6) | static_cast<unsigned>(v);
        count += 6;
        if (count >= 8) {
            count -= 8;
            out.push_back(static_cast<char>((bits >> count) & 0xFF));
        }
    }
    return out;
}

inline std::string sha1(const std::string& input) {
    uint32_t h[5] = {0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u};

    std::string msg = input;
    uint64_t bitLen = uint64_t(msg.size()) * 8;
    msg.push_back(static_cast<char>(0x80));
    while (msg.size() % 64 != 56) msg.push_back('\0');
    for (int i = 7; i >= 0; --i)
        msg.push_back(static_cast<char>((bitLen >> (i * 8)) & 0xFF));

    for (size_t off = 0; off < msg.size(); off += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; ++i) {
            const unsigned char* p = reinterpret_cast<const unsigned char*>(msg.data() + off + 4 * i);
            w[i] = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
        }
        for (int i = 16; i < 80; ++i) {
            uint32_t x = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
            w[i] = (x << 1) | (x >> 31);
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; ++i) {
            uint32_t f, k;
            if (i < 20)      { f = (b & c) | (~b & d);           k = 0x5A827999u; }
            else if (i < 40) { f = b ^ c ^ d;                    k = 0x6ED9EBA1u; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d);  k = 0x8F1BBCDCu; }
            else             { f = b ^ c ^ d;                    k = 0xCA62C1D6u; }
            uint32_t tmp = ((a << 5) | (a >> 27)) + f + e + k + w[i];
            e = d; d = c;
            c = (b << 30) | (b >> 2);
            b = a; a = tmp;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }

    std::string digest;
    digest.reserve(20);
    for (int i = 0; i < 5; ++i)
        for (int byte = 3; byte >= 0; --byte)
            digest.push_back(static_cast<char>((h[i] >> (byte * 8)) & 0xFF));
    return digest;
}

// RFC 6455 §4.2.2: accept = base64(SHA1(key + magicGUID))
inline std::string websocketAcceptKey(const std::string& clientKey) {
    std::string digest = sha1(clientKey + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
    return base64Encode(reinterpret_cast<const unsigned char*>(digest.data()), digest.size());
}

// ---- Frame codec -------------------------------------------------------

// Server->client text frame (never masked, per RFC 6455).
inline void appendWsTextFrame(std::string& out, const std::string& payload) {
    out.push_back(static_cast<char>(0x81));  // FIN + text opcode
    size_t len = payload.size();
    if (len < 126) {
        out.push_back(static_cast<char>(len));
    } else if (len < 65536) {
        out.push_back(static_cast<char>(126));
        out.push_back(static_cast<char>(len >> 8));
        out.push_back(static_cast<char>(len & 0xFF));
    } else {
        out.push_back(static_cast<char>(127));
        for (int i = 7; i >= 0; --i)
            out.push_back(static_cast<char>((uint64_t(len) >> (i * 8)) & 0xFF));
    }
    out += payload;
}

enum class WsFrameStatus { NeedMore, Ok, Error };
struct WsFrame {
    int opcode = 0;
    std::string payload;
};

// Client->server frame (must be masked, per RFC 6455). Consumes one frame
// from the front of `in` on success.
inline WsFrameStatus decodeWsFrame(std::string& in, WsFrame& out) {
    if (in.size() < 2) return WsFrameStatus::NeedMore;
    int opcode = in[0] & 0x0F;
    bool fin = (in[0] & 0x80) != 0;
    bool masked = (in[1] & 0x80) != 0;
    size_t len = static_cast<unsigned char>(in[1]) & 0x7F;
    size_t headerLen = 2;

    if (len == 126) {
        if (in.size() < 4) return WsFrameStatus::NeedMore;
        // Length bytes >= 128 are negative as plain `char`; widen through
        // unsigned char or the frame is read as gigantic and stalls forever.
        len = (size_t(static_cast<unsigned char>(in[2])) << 8) |
              static_cast<unsigned char>(in[3]);
        headerLen = 4;
    } else if (len == 127) {
        if (in.size() < 10) return WsFrameStatus::NeedMore;
        len = 0;
        for (int i = 0; i < 8; ++i)
            len = (len << 8) | static_cast<unsigned char>(in[2 + i]);
        headerLen = 10;
    }

    if (!masked) return WsFrameStatus::Error;      // clients must mask
    if (in.size() < headerLen + 4 + len) return WsFrameStatus::NeedMore;

    const unsigned char mask[4] = {
        static_cast<unsigned char>(in[headerLen]),
        static_cast<unsigned char>(in[headerLen + 1]),
        static_cast<unsigned char>(in[headerLen + 2]),
        static_cast<unsigned char>(in[headerLen + 3])};
    std::string payload = in.substr(headerLen + 4, len);
    for (size_t i = 0; i < payload.size(); ++i)
        payload[i] = static_cast<char>(static_cast<unsigned char>(payload[i]) ^ mask[i % 4]);

    in.erase(0, headerLen + 4 + len);
    out.opcode = opcode;
    out.payload = std::move(payload);
    if (!fin) return WsFrameStatus::Error;  // fragmentation unused in this protocol
    return WsFrameStatus::Ok;
}

}  // namespace nepali

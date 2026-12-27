// SPDX-License-Identifier: GPL-3.0-or-later
// Message format, encryption and replay rules. No Arduino code, so test/test_protocol.cpp runs on a PC.
//
// Packet: format (1) | type (1) | sender id (4) | counter (4) | nonce (24) | tag (16) | ciphertext
// The first 10 bytes are readable by anyone nearby but authenticated. XChaCha20-Poly1305 with a fresh
// random 24-byte nonce per packet, so no nonce state has to survive a reboot.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <monocypher.h>

namespace cyd {

constexpr size_t kMaxPacket = 250;  // ESP-NOW v1 limit; every ESP-NOW version can receive it.
constexpr size_t kHeader = 10, kNonce = 24, kTag = 16, kOverhead = kHeader + kNonce + kTag;
constexpr size_t kMaxName = 16, kMaxText = kMaxPacket - kOverhead;  // bytes of UTF-8; 200, as in Tonalli Chat
static_assert(kMaxText == 200, "Tonalli sends up to 200 bytes");
constexpr uint16_t kLanPort = 4406;  // UDP port for the same packets on a home network
constexpr uint8_t kFormat = 0xC1;  // CYD messenger, version 1
// kPhoneText was written in Tonalli and sent by the board that phone or PC is linked to.
enum Type : uint8_t { kText = 1, kAck = 2, kHello = 3, kPhoneText = 4 };
inline bool isText(uint8_t type) { return type == kText || type == kPhoneText; }

struct Key { uint8_t bytes[32]; };
struct Message { uint8_t type = 0; uint32_t sender = 0, counter = 0; std::string text; uint32_t ackTo = 0, ackCounter = 0; };

inline void put32(uint8_t* p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i)); }
inline uint32_t get32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }

// Cut to at most `limit` bytes without splitting a UTF-8 character.
inline std::string clip(const std::string& s, size_t limit) {
    if (s.size() <= limit) return s;
    while (limit > 0 && (uint8_t(s[limit]) & 0xC0) == 0x80) limit--;
    return s.substr(0, limit);
}

// Newlines and tabs from a phone or PC become spaces; a message is one paragraph here.
inline std::string oneLine(std::string s) {
    for (char& c : s) if (uint8_t(c) < 0x20 || c == 0x7F) c = ' ';
    return s;
}

// Text from the air goes to the screen: keep only well-formed UTF-8 without control characters.
inline bool cleanText(const std::string& s) {
    for (size_t i = 0; i < s.size();) {
        uint8_t c = uint8_t(s[i]);
        int extra = c < 0x80 ? 0 : (c >= 0xC2 && c <= 0xDF) ? 1 : (c >= 0xE0 && c <= 0xEF) ? 2 : (c >= 0xF0 && c <= 0xF4) ? 3 : -1;
        if (extra < 0 || c < 0x20 || c == 0x7F || i + extra >= s.size()) return false;
        for (int k = 1; k <= extra; k++) if ((uint8_t(s[i + k]) & 0xC0) != 0x80) return false;
        i += extra + 1;
    }
    return true;
}

// ---- Two kinds of text get special treatment on the screen; both are ordinary messages everywhere else.
inline bool isAlert(const std::string& s) { return s.size() > 3 && s.compare(0, 3, "!! ") == 0; }
struct Place { double lat = 0, lon = 0; };
inline bool parsePlace(const std::string& s, Place& out) {  // "geo:19.43260,-99.13320"
    if (s.compare(0, 4, "geo:") != 0 || s.size() > 40 || s.find_first_not_of("0123456789.,-", 4) != std::string::npos) return false;
    const char* p = s.c_str() + 4; char* end;
    out.lat = strtod(p, &end); if (end == p || *end != ',') return false;
    p = end + 1; out.lon = strtod(p, &end);
    return end != p && !*end && std::fabs(out.lat) <= 90 && std::fabs(out.lon) <= 180;
}
inline double metersBetween(Place a, Place b) {
    const double r = 0.017453292519943295; double y = std::sin((b.lat - a.lat) * r / 2), x = std::sin((b.lon - a.lon) * r / 2);
    return 12742000 * std::asin(std::sqrt(std::fmin(1, y * y + std::cos(a.lat * r) * std::cos(b.lat * r) * x * x)));
}
inline int eighthTowards(Place a, Place b) {  // 0 north, 2 east, 4 south, 6 west
    const double r = 0.017453292519943295; double d = (b.lon - a.lon) * r;
    double angle = std::atan2(std::sin(d) * std::cos(b.lat * r), std::cos(a.lat * r) * std::sin(b.lat * r) - std::sin(a.lat * r) * std::cos(b.lat * r) * std::cos(d));
    return int(std::lround(angle / (r * 45)) + 8) % 8;
}

// ---- Group code: 18 random characters (90 bits) plus 2 check characters, shown as XXXX-XXXX-XXXX-XXXX-XXXX.
inline const char* alphabet() { return "0123456789ABCDEFGHJKMNPQRSTVWXYZ"; }  // Crockford: no I L O U

inline void codeCheck(const std::string& body, char out[2]) {
    uint8_t h[2];
    crypto_blake2b(h, sizeof h, reinterpret_cast<const uint8_t*>(body.data()), body.size());
    out[0] = alphabet()[h[0] & 31]; out[1] = alphabet()[h[1] & 31];
}
inline std::string makeCode(const uint8_t random[18]) {
    std::string body;
    for (int i = 0; i < 18; i++) body += alphabet()[random[i] & 31];
    char check[2]; codeCheck(body, check);
    return body + check[0] + check[1];
}
inline std::string prettyCode(const std::string& code) {
    std::string out;
    for (size_t i = 0; i < code.size(); i++) { if (i && i % 4 == 0) out += '-'; out += code[i]; }
    return out;
}
// Accepts lower case, spaces and dashes, and the usual O/0 and I/L/1 mix-ups. Empty if the code is wrong.
inline std::string parseCode(const std::string& typed) {
    std::string code;
    for (char c : typed) {
        if (c >= 'a' && c <= 'z') c = char(c - 32);
        if (c == ' ' || c == '-') continue;
        if (c == 'O') c = '0';
        if (c == 'I' || c == 'L') c = '1';
        if (!strchr(alphabet(), c) || c == 0) return "";
        code += c;
    }
    if (code.size() != 20) return "";
    char check[2]; codeCheck(code.substr(0, 18), check);
    return code[18] == check[0] && code[19] == check[1] ? code : "";
}
inline Key keyFromCode(const std::string& code) {
    static const uint8_t label[] = "tonalli cyd messenger group key v1";
    Key key;
    crypto_blake2b_keyed(key.bytes, sizeof key.bytes, reinterpret_cast<const uint8_t*>(code.data()), code.size(), label, sizeof label - 1);
    return key;
}

// ---- Packets. `nonce` must be 24 fresh bytes from a real random source.
inline size_t seal(uint8_t out[kMaxPacket], const Key& key, const Message& m, const uint8_t nonce[kNonce]) {
    uint8_t plain[kMaxPacket - kOverhead]; size_t size = 0;
    if (isText(m.type) || m.type == kHello) {  // a hello carries the sender's name as its text
        if (m.text.empty() || m.text.size() > (m.type == kHello ? kMaxName : kMaxText) || !cleanText(m.text)) return 0;
        memcpy(plain, m.text.data(), size = m.text.size());
    } else if (m.type == kAck) {
        put32(plain, m.ackTo); put32(plain + 4, m.ackCounter); size = 8;
    } else return 0;
    out[0] = kFormat; out[1] = m.type;
    put32(out + 2, m.sender); put32(out + 6, m.counter);
    memcpy(out + kHeader, nonce, kNonce);
    crypto_aead_lock(out + kOverhead, out + kHeader + kNonce, key.bytes, nonce, out, kHeader, plain, size);
    crypto_wipe(plain, sizeof plain);
    return kOverhead + size;
}
inline bool open(Message& m, const Key& key, const uint8_t* in, size_t length) {
    if (length <= kOverhead || length > kMaxPacket || in[0] != kFormat) return false;
    uint8_t plain[kMaxPacket - kOverhead]; size_t size = length - kOverhead;
    if (crypto_aead_unlock(plain, in + kHeader + kNonce, key.bytes, in + kHeader, in, kHeader, in + kOverhead, size) != 0) return false;
    m = Message(); m.type = in[1]; m.sender = get32(in + 2); m.counter = get32(in + 6);
    if (m.type == kAck) {
        if (size != 8) return false;
        m.ackTo = get32(plain); m.ackCounter = get32(plain + 4);
        return true;
    }
    if (!(isText(m.type) || (m.type == kHello && size <= kMaxName))) return false;
    m.text.assign(reinterpret_cast<const char*>(plain), size);
    return cleanText(m.text);
}

// ---- Replay rule. Each sender's counter only goes up and is saved, and so is the last one seen from each
// sender. Senders finish one message before starting the next, so an older counter is never legitimate.
enum class Seen { New, Repeat, Old };  // Repeat: our tick was lost, so acknowledge again but do not show.
class ReplayGuard {
public:
    static constexpr size_t kMaxPeers = 32;
    Seen check(uint32_t sender, uint32_t counter) const {
        auto it = last_.find(sender);
        if (it == last_.end()) return counter ? Seen::New : Seen::Old;
        return counter > it->second ? Seen::New : counter == it->second ? Seen::Repeat : Seen::Old;
    }
    bool hasRoom(uint32_t sender) const { return last_.count(sender) || last_.size() < kMaxPeers; }
    void set(uint32_t sender, uint32_t counter) { last_[sender] = counter; }
    const std::map<uint32_t, uint32_t>& all() const { return last_; }
    void clear() { last_.clear(); }
private:
    std::map<uint32_t, uint32_t> last_;
};

}  // namespace cyd

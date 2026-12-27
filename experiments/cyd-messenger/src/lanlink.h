// SPDX-License-Identifier: GPL-3.0-or-later
// Encryption of the Wi-Fi link to Tonalli. crates/mesh-gateway/src/lan.rs is the other side. No Arduino code here.
//
// Tonalli finds the board with a UDP broadcast, opens a TCP connection and sends 16 random bytes; the board
// answers with 16 of its own. Then both send frames: size (2, big-endian) | nonce (24) | ciphertext | tag (16).
// Each frame authenticates its direction, both random values and its position, so frames recorded from another
// connection, repeated, reordered or sent back are rejected. An empty frame only says "still here".
// The key is random, one per board, and Tonalli receives it only over paired Bluetooth or USB.
#pragma once
#include "protocol.h"

namespace cyd {
constexpr uint16_t kLinkPort = 4407;
constexpr size_t kHelloSize = 16, kMaxPlain = 1024;
constexpr uint32_t kLinkBeat = 5000, kLinkLost = 15000;

inline std::string findRequest(uint32_t node) { uint8_t b[4]; put32(b, node); return "CYD?" + std::string(reinterpret_cast<char*>(b), 4); }
inline std::string findAnswer(uint32_t node) { std::string s = findRequest(node); s[3] = '!'; return s; }

class LanChannel {
public:
    void begin(const Key& key, const uint8_t client[kHelloSize], const uint8_t board[kHelloSize], bool isBoard) {
        key_ = key; sent_ = received_ = 0; me_ = isBoard ? 2 : 1;
        memcpy(bound_ + 1, client, kHelloSize); memcpy(bound_ + 1 + kHelloSize, board, kHelloSize);
    }
    std::string seal(const std::string& plain, const uint8_t nonce[kNonce]) {
        size_t n = plain.size() + kNonce + kTag; std::string out(2 + n, '\0');
        uint8_t* p = reinterpret_cast<uint8_t*>(&out[0]);
        p[0] = uint8_t(n >> 8); p[1] = uint8_t(n); memcpy(p + 2, nonce, kNonce); bind(me_, sent_++);
        crypto_aead_lock(p + 2 + kNonce, p + 2 + kNonce + plain.size(), key_.bytes, nonce, bound_, sizeof bound_, reinterpret_cast<const uint8_t*>(plain.data()), plain.size());
        return out;
    }
    // Takes one frame off the front of `in`. 1: `plain` is set, 0: more bytes needed, -1: hang up.
    int open(std::string& in, std::string& plain) {
        if (in.size() < 2) return 0;
        const uint8_t* p = reinterpret_cast<const uint8_t*>(in.data()); size_t n = size_t(p[0]) << 8 | p[1];
        if (n < kNonce + kTag || n > kMaxPlain + kNonce + kTag) return -1;
        if (in.size() < 2 + n) return 0;
        plain.assign(n - kNonce - kTag, '\0'); bind(uint8_t(3 - me_), received_);
        if (crypto_aead_unlock(reinterpret_cast<uint8_t*>(&plain[0]), p + 2 + n - kTag, key_.bytes, p + 2, bound_, sizeof bound_, p + 2 + kNonce, plain.size())) return -1;
        received_++; in.erase(0, 2 + n); return 1;
    }
private:
    void bind(uint8_t from, uint32_t position) { bound_[0] = from; put32(bound_ + 1 + 2 * kHelloSize, position); }
    Key key_; uint8_t bound_[1 + 2 * kHelloSize + 4]; uint32_t sent_ = 0, received_ = 0; uint8_t me_ = 0;
};
}  // namespace cyd

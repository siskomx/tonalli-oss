// SPDX-License-Identifier: GPL-3.0-or-later
// Signed firmware files for updates over Wi-Fi. No Arduino code here: the signing tool and the tests use it on a PC.
// File: the board's mark, 8 bytes | version u32 LE | image size u32 LE | EdDSA signature 64 | image.
// The signature covers the first 16 bytes and the BLAKE2b hash of the image.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include "monocypher.h"

#define CYD_VERSION "0.7.0"  // raise it for every update: boards refuse older ones

namespace cyd {
constexpr const char* kVersion = CYD_VERSION;
inline uint32_t versionCode(const char* s) {
    uint32_t code = 0;
    for (int i = 0; i < 3; i++) { char* end; code = code * 1000 + strtoul(s, &end, 10); s = *end ? end + 1 : end; }
    return code;
}
constexpr uint32_t kTrial = 5 * 60 * 1000;  // for new firmware to get its page running, or be replaced by the old one
constexpr size_t kFirmwareHead = 80;
// Each kind of board has its own mark, so it refuses files made for the other. The signature covers the mark.
constexpr char kMark40[8] = {'C', 'Y', 'D', 'F', 'W', '1', 0, 0}, kMarkC5[8] = {'C', 'Y', 'D', 'C', '5', '1', 0, 0};
#ifdef CYD_C5
constexpr const char* kFirmwareMagic = kMarkC5;
#else
constexpr const char* kFirmwareMagic = kMark40;
#endif
// For the signing tool: the mark for an ESP-IDF image, from the chip number in it, or null.
inline const char* markFor(const std::string& image) {
    if (image.size() < 1024 || uint8_t(image[0]) != 0xE9 || image[13]) return nullptr;
    return image[12] == 0 ? kMark40 : image[12] == 23 ? kMarkC5 : nullptr;
}
// 0 if this is not the start of a firmware file. Only a hint: the signature is checked with the whole file.
inline uint32_t firmwareVersion(const uint8_t head[12]) { return memcmp(head, kFirmwareMagic, 8) ? 0 : head[8] | head[9] << 8 | head[10] << 16 | uint32_t(head[11]) << 24; }
inline std::string versionText(uint32_t code) { return std::to_string(code / 1000000) + "." + std::to_string(code / 1000 % 1000) + "." + std::to_string(code % 1000); }
// The wait before another PIN: 15 seconds, doubled for every 5 wrong tries since the last login, up to 64 minutes.
inline uint32_t pinWait(uint32_t wrong) { return 15000u << (wrong / 5 < 8 ? wrong / 5 : 8); }
// Where to look for updates: plain http, because the board has no room for https. The signature protects the file.
inline bool goodSource(const std::string& s) {
    return s.size() > 7 && s.size() <= 200 && s.compare(0, 7, "http://") == 0 && s[7] != '/' && std::all_of(s.begin(), s.end(), [](char c) { return c > 32 && c < 127; });
}
inline void firmwareMessage(uint8_t out[80], const uint8_t head[16], crypto_blake2b_ctx* hash) {
    memcpy(out, head, 16); crypto_blake2b_final(hash, out + 16);
}

class FirmwareReader {
public:
    enum Result { More, Ready, NotFirmware, Older, Forged };
    FirmwareReader(const uint8_t key[32], uint32_t current) : current_(current) { memcpy(key_, key, 32); crypto_blake2b_init(&hash_, 64); }
    // Passes the image to write(data, size) as it arrives. Nothing written may be used unless the last result is Ready.
    template <class Write> Result feed(const uint8_t* data, size_t size, Write write) {
        if (result_ > Ready) return result_;
        size_t n = std::min(size, kFirmwareHead - have_);
        memcpy(head_ + have_, data, n); have_ += n; data += n; size -= n;
        if (have_ < kFirmwareHead) return More;
        if (n) {
            if (memcmp(head_, kFirmwareMagic, 8) || !imageSize()) return result_ = NotFirmware;
            if (number(8) < current_) return result_ = Older;
        }
        if (size > imageSize() - done_) return result_ = NotFirmware;
        if (size) { crypto_blake2b_update(&hash_, data, size); write(data, size); done_ += size; }
        if (done_ < imageSize() || result_ == Ready) return result_;
        uint8_t message[80]; firmwareMessage(message, head_, &hash_);
        return result_ = crypto_eddsa_check(head_ + 16, key_, message, sizeof message) ? Forged : Ready;
    }
    uint32_t imageSize() const { return have_ < kFirmwareHead ? 0 : number(12); }
    uint32_t done() const { return done_; }
private:
    uint32_t number(int at) const { return head_[at] | head_[at + 1] << 8 | head_[at + 2] << 16 | uint32_t(head_[at + 3]) << 24; }
    uint8_t key_[32], head_[kFirmwareHead]; size_t have_ = 0; uint32_t done_ = 0, current_; crypto_blake2b_ctx hash_; Result result_ = More;
};
}  // namespace cyd

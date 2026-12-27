// SPDX-License-Identifier: GPL-3.0-or-later
// Makes the update key and signs firmware with it. update.ps1 runs this.
//   sign key  <secret file> <public header>          makes the secret once and writes its public half
//   sign file <secret file> <firmware.bin> <output>
#ifdef _WIN32
#define _CRT_RAND_S
#else
#include <fcntl.h>
#include <unistd.h>
#endif
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include "../src/firmware.h"

static std::string load(const char* path) { std::ifstream f(path, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
static bool save(const char* path, const std::string& s) { std::ofstream f(path, std::ios::binary); f.write(s.data(), std::streamsize(s.size())); f.close(); return bool(f); }
// Only the owner may read the secret. On Windows the user folder's own permissions do this.
static bool saveSecret(const char* path, const std::string& s) {
#ifdef _WIN32
    return save(path, s);
#else
    int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (fd < 0) return false;
    bool ok = write(fd, s.data(), s.size()) == ssize_t(s.size());
    return close(fd) == 0 && ok;
#endif
}
static bool randomSeed(uint8_t out[32]) {
#ifdef _WIN32
    for (int i = 0; i < 32; i++) { unsigned v; if (rand_s(&v)) return false; out[i] = uint8_t(v); }
    return true;
#else
    std::ifstream f("/dev/urandom", std::ios::binary); return bool(f.read(reinterpret_cast<char*>(out), 32));
#endif
}
static int fail(const char* why) { fprintf(stderr, "%s\n", why); return 1; }

int main(int argc, char** argv) {
    std::string mode = argc > 1 ? argv[1] : "";
    if (!(mode == "key" && argc == 4) && !(mode == "file" && argc == 5)) return fail("usage: sign key <secret> <header> | sign file <secret> <firmware.bin> <output>");
    std::string seed = load(argv[2]);
    if (seed.empty() && mode == "key") {
        if (std::ifstream(argv[2])) return fail("The key file is empty. Restore it from your copy.");
        seed.resize(32);
        if (!randomSeed(reinterpret_cast<uint8_t*>(&seed[0])) || !saveSecret(argv[2], seed)) return fail("The key could not be saved.");
    }
    if (seed.size() != 32) return fail("The key file is missing or damaged.");
    uint8_t secret[64], shared[32], copy[32]; memcpy(copy, seed.data(), 32); crypto_eddsa_key_pair(secret, shared, copy);
    if (mode == "key") {
        std::string h = "// Made by update.ps1. The public half of the update key: not a secret, but particular to its owner.\n#pragma once\nconstexpr uint8_t kUpdateKey[32] = {";
        for (int i = 0; i < 32; i++) h += (i ? ", " : "") + std::to_string(shared[i]);
        return save(argv[3], h + "};\n") ? 0 : fail("The public key could not be written.");
    }
    std::string image = load(argv[3]);
    if (image.size() < 1024 || uint8_t(image[0]) != 0xE9) return fail("That is not a firmware image.");
    uint8_t head[cyd::kFirmwareHead]; memcpy(head, cyd::kFirmwareMagic, 8);
    uint32_t numbers[2] = {cyd::versionCode(cyd::kVersion), uint32_t(image.size())};
    for (int i = 0; i < 8; i++) head[8 + i] = uint8_t(numbers[i / 4] >> (i % 4 * 8));
    crypto_blake2b_ctx hash; crypto_blake2b_init(&hash, 64); crypto_blake2b_update(&hash, reinterpret_cast<const uint8_t*>(image.data()), image.size());
    uint8_t message[80]; cyd::firmwareMessage(message, head, &hash); crypto_eddsa_sign(head + 16, secret, message, sizeof message);
    return save(argv[4], std::string(reinterpret_cast<char*>(head), sizeof head) + image) ? 0 : fail("The signed file could not be written.");
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Runs on a PC: ./test/run.ps1
#include "../src/protocol.h"
#include "../src/lanlink.h"
#include "../src/firmware.h"
#include "../src/meshlink.h"
#include <cstdio>
#include <cstdlib>
#include <random>
#include <set>
using namespace cyd;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)

static std::random_device rd;
static void fill(uint8_t* p, size_t n) { while (n--) *p++ = uint8_t(rd()); }
static size_t pack(uint8_t* out, const Key& k, const Message& m) { uint8_t n[kNonce]; fill(n, kNonce); return seal(out, k, m, n); }

static const char* kVector = "002c404142434445464748494a4b4c4d4e4f5051525354555657bc566911b3e32745cdc4322a27c08c9a0541a924";
int main() {
    // The crypto library itself: XChaCha20-Poly1305 vector, draft-irtf-cfrg-xchacha-03 A.3.1.
    {
        const char* text = "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.";
        uint8_t key[32], nonce[24], ad[12] = {0x50,0x51,0x52,0x53,0xc0,0xc1,0xc2,0xc3,0xc4,0xc5,0xc6,0xc7}, c[114], tag[16];
        for (int i = 0; i < 32; i++) key[i] = uint8_t(0x80 + i);
        for (int i = 0; i < 24; i++) nonce[i] = uint8_t(0x40 + i);
        const uint8_t want[16] = {0xc0,0x87,0x59,0x24,0xc1,0xc7,0x98,0x79,0x47,0xde,0xaf,0xd8,0x78,0x0a,0xcf,0x49};
        CHECK(strlen(text) == 114);
        crypto_aead_lock(c, tag, key, nonce, ad, 12, reinterpret_cast<const uint8_t*>(text), 114);
        CHECK(c[0] == 0xbd && c[1] == 0x6d && c[2] == 0x17 && c[3] == 0x9d);
        CHECK(!memcmp(tag, want, 16));
    }
    // Codes
    uint8_t r[18]; fill(r, 18);
    std::string code = makeCode(r);
    CHECK(code.size() == 20 && parseCode(prettyCode(code)) == code);
    std::string lower = prettyCode(code); for (char& c : lower) if (c >= 'A' && c <= 'Z') c = char(c + 32);
    CHECK(parseCode(lower) == code);
    CHECK(parseCode(code.substr(1)).empty() && parseCode("").empty() && parseCode("ñ").empty());
    int accepted = 0;  // one wrong character: 2 check characters miss about 1 in 1024
    for (int i = 0; i < 18; i++) for (int k = 0; k < 32; k++) { std::string bad = code; if (bad[i] == alphabet()[k]) continue; bad[i] = alphabet()[k]; accepted += !parseCode(bad).empty(); }
    CHECK(accepted < 8);
    Key key = keyFromCode(code), other = keyFromCode(makeCode((fill(r, 18), r)));

    // Round trip, including the largest message and Spanish
    uint8_t p[kMaxPacket], q[kMaxPacket + 1]; Message in, out;
    in.type = kText; in.sender = 0xA1B2C3D4; in.counter = 7; in.text = "¿Dónde estás? Ven a casa, niño";
    size_t n = pack(p, key, in);
    CHECK(n && open(out, key, p, n) && out.text == in.text && out.sender == in.sender && out.counter == 7);
    CHECK(!open(out, other, p, n));
    Message big = in; big.text = std::string(kMaxText, 'x');
    CHECK(pack(q, key, big) == kMaxPacket && open(out, key, q, kMaxPacket) && out.text == big.text);
    big.text += 'x'; CHECK(pack(q, key, big) == 0);
    Message empty = in; empty.text = ""; CHECK(pack(q, key, empty) == 0);

    // Tampering: every single bit, every truncation
    for (size_t i = 0; i < n * 8; i++) { memcpy(q, p, n); q[i / 8] ^= uint8_t(1 << (i % 8)); CHECK(!open(out, key, q, n)); }
    for (size_t i = 0; i < n; i++) CHECK(!open(out, key, p, i));
    memcpy(q, p, n); q[n] = 0; CHECK(!open(out, key, q, n + 1));
    for (int i = 0; i < 20000; i++) { size_t l = rd() % (kMaxPacket + 1); fill(q, l); if (l > 1) { q[0] = kFormat; q[1] = uint8_t(1 + i % 4); } CHECK(!open(out, key, q, l)); }

    // Ticks are authenticated too
    Message ack; ack.type = kAck; ack.sender = 5; ack.ackTo = in.sender; ack.ackCounter = 7;
    n = pack(p, key, ack);
    CHECK(n && open(out, key, p, n) && out.type == kAck && out.ackTo == in.sender && out.ackCounter == 7 && !open(out, other, p, n));

    Message hello; hello.type = kHello; hello.sender = 5; hello.counter = 1; hello.text = "Mamá";
    n = pack(p, key, hello); CHECK(n && open(out, key, p, n) && out.type == kHello && out.text == "Mamá");
    hello.text = std::string(kMaxName + 1, 'n'); CHECK(pack(p, key, hello) == 0);

    // Nonces differ for the same message, so the packets do too
    std::set<std::string> nonces;
    for (int i = 0; i < 5000; i++) { n = pack(p, key, in); nonces.insert(std::string(reinterpret_cast<char*>(p) + kHeader, kNonce)); }
    CHECK(nonces.size() == 5000);

    // Replay, also after the receiver restarts from its saved counters
    ReplayGuard g;
    CHECK(g.check(1, 0) == Seen::Old && g.check(1, 5) == Seen::New); g.set(1, 5);
    CHECK(g.check(1, 5) == Seen::Repeat && g.check(1, 4) == Seen::Old && g.check(1, 6) == Seen::New && g.check(2, 1) == Seen::New);
    ReplayGuard rebooted; for (auto& e : g.all()) rebooted.set(e.first, e.second);
    CHECK(rebooted.check(1, 5) == Seen::Repeat && rebooted.check(1, 3) == Seen::Old && rebooted.check(1, 6) == Seen::New);
    for (uint32_t i = 10; g.all().size() < ReplayGuard::kMaxPeers; i++) g.set(i, 1);
    CHECK(!g.hasRoom(9999) && g.hasRoom(1));

    // Text handling
    CHECK(clip("niño", 3) == "ni" && clip("niño", 4) == "niñ" && clip("abc", 9) == "abc");
    CHECK(cleanText("¡Sí! ok") && !cleanText("a\nb") && !cleanText("\xC3") && !cleanText("\xFF") && !cleanText("\xC0\xAF"));
    CHECK(oneLine("a\nb\tc") == "a b c");

    // Tonalli link: asks for the configuration, then sends and receives text
    MeshLink link(0x80000005, "1.0.0-cyd");
    link.addNode(5, "Mamá");
    const uint8_t want[] = {0x18, 0xAC, 0x02};  // ToRadio.want_config_id = 300
    CHECK(link.receive(want, sizeof want) && link.active());
    std::string f, last; int frames = 0;
    while (link.next(f)) { last = f; frames++; CHECK(!f.empty() && f.size() < 200); }
    CHECK(frames == 6 && last == std::string("\x38\xAC\x02", 3));  // my info, metadata, 2 nodes, channel, complete
    std::string data = pb::num(1, 1) + pb::bytes(2, "Hola\nniño"), packet = pb::fixed(1, 0x80000005) + pb::fixed(2, 0xFFFFFFFF) + pb::bytes(4, data) + pb::fixed(6, 9);
    std::string to = pb::bytes(1, packet);
    MeshLink::Text t;
    CHECK(link.receive(reinterpret_cast<const uint8_t*>(to.data()), to.size()) && link.takeText(t) && t.text == "Hola niño" && !link.takeText(t));
    std::string direct = pb::bytes(1, pb::fixed(2, 77) + pb::bytes(4, data));  // not for the whole group: never broadcast it
    link.receive(reinterpret_cast<const uint8_t*>(direct.data()), direct.size()); CHECK(!link.takeText(t));
    for (size_t i = 0; i < to.size(); i++) { link.receive(reinterpret_cast<const uint8_t*>(to.data()), i); }
    while (link.takeText(t)) {}
    for (int i = 0; i < 20000; i++) { size_t l = rd() % 200; fill(q, l); link.receive(q, l); while (link.takeText(t)) CHECK(cleanText(t.text) && t.text.size() <= kMaxText); }
    CHECK(link.receive(want, sizeof want));  // random bytes may have been a valid disconnect
    while (link.next(f)) {}
    link.pushText(5, 42, "ok"); CHECK(link.next(f) && f == pb::bytes(2, pb::fixed(1, 5) + pb::fixed(2, 0xFFFFFFFF) + pb::bytes(4, pb::num(1, 1) + pb::bytes(2, "ok")) + pb::fixed(6, 42)));
    for (int i = 0; i < 500; i++) link.pushText(5, i, "x");
    int kept = 0; while (link.next(f)) kept++; CHECK(kept == int(MeshLink::kMaxFrames));
    link.reset(); link.pushText(5, 1, "x"); CHECK(!link.next(f));
    SerialFrames sf; int got = 0; std::string wire = "boot noise\x94" + SerialFrames::wrap(to) + SerialFrames::wrap(to);
    for (char c : wire) if (sf.feed(uint8_t(c))) { CHECK(sf.frame == to); got++; }
    CHECK(got == 2);
    // Wi-Fi link to Tonalli: both sides, tampering, repeats and a frame sent back.
    { Key wk; uint8_t cl[16], bo[16], no[kNonce]; for (int i = 0; i < 32; i++) wk.bytes[i] = uint8_t(i);
    for (int i = 0; i < 16; i++) { cl[i] = uint8_t(0x10 + i); bo[i] = uint8_t(0x20 + i); } for (int i = 0; i < 24; i++) no[i] = uint8_t(0x40 + i);
    LanChannel phone, board; phone.begin(wk, cl, bo, false); board.begin(wk, cl, bo, true);
    std::string a = phone.seal("hola", no), b = phone.seal("", no), in, out;
    std::string hex; for (char c : a) { char h[3]; snprintf(h, 3, "%02x", uint8_t(c)); hex += h; }
    if (hex != kVector) puts(hex.c_str());
    CHECK(hex == kVector);  // the same bytes are checked in crates/mesh-gateway/src/lan.rs
    in = a.substr(0, 9); CHECK(board.open(in, out) == 0); in = a + b;
    CHECK(board.open(in, out) == 1 && out == "hola"); CHECK(board.open(in, out) == 1 && out.empty() && in.empty());
    in = a; CHECK(board.open(in, out) == -1);                                // repeated
    in = a; CHECK(phone.open(in, out) == -1);                                // sent back
    LanChannel other; bo[0] ^= 1; other.begin(wk, cl, bo, true); in = a; CHECK(other.open(in, out) == -1);  // another connection
    bo[0] ^= 1; other.begin(wk, cl, bo, true); in = a; in[30] ^= 1; CHECK(other.open(in, out) == -1);
    in = std::string("\xff\xff", 2); CHECK(other.open(in, out) == -1); }
    { Place mx, p; CHECK(parsePlace("geo:19.43260,-99.13320", mx)); CHECK(parsePlace("geo:20.43260,-99.13320", p));
      double m = metersBetween(mx, p); CHECK(m > 110000 && m < 112500 && eighthTowards(mx, p) == 0 && eighthTowards(p, mx) == 4);
      CHECK(parsePlace("geo:19.4326,-98", p) && eighthTowards(mx, p) == 2 && eighthTowards(p, mx) == 6 && metersBetween(mx, mx) == 0);
      for (const char* bad : {"geo:", "geo:1", "geo:1,", "geo:91,0", "geo:1,181", "geo:1,2,3", "geo:nan,1", "hi", "geo:1,2 x"}) CHECK(!parsePlace(bad, p));
      CHECK(isAlert("!! Help") && !isAlert("!! ") && !isAlert("Help !! me")); }
    { MeshLink l(0x80000005, "1-cyd"); uint8_t want2[] = {0x18, 7}; l.receive(want2, 2); std::string g; while (l.next(g)) {}
      l.pushQuestion(5, 9, 'A', "hi"); CHECK(l.next(g) && g == pb::bytes(2, pb::fixed(1, 5) + pb::fixed(2, 0x80000005) + pb::bytes(4, pb::num(1, 256) + pb::bytes(2, "Ahi")) + pb::fixed(6, 9)));
      std::string ans = pb::bytes(1, pb::fixed(1, 0x80000005) + pb::fixed(2, 0x80000005) + pb::bytes(4, pb::num(1, 256) + pb::bytes(2, "A.ok")));
      CHECK(l.receive(reinterpret_cast<const uint8_t*>(ans.data()), ans.size()) && l.takeAnswer(g) && g == "A.ok"); MeshLink::Text none; CHECK(!l.takeText(none));
      // Receipts carry the packet number both ways, and are not mistaken for answers.
      std::string msg = pb::bytes(1, pb::fixed(1, 0x80000005) + pb::fixed(2, 0xFFFFFFFF) + pb::bytes(4, pb::num(1, 1) + pb::bytes(2, "hi")) + pb::fixed(6, 0x01020304));
      CHECK(l.receive(reinterpret_cast<const uint8_t*>(msg.data()), msg.size()) && l.takeText(none) && none.text == "hi" && none.packet == 0x01020304);
      l.pushReceipt(5, none.packet, 2); CHECK(l.next(g) && g == pb::bytes(2, pb::fixed(1, 5) + pb::fixed(2, 0x80000005) + pb::bytes(4, pb::num(1, 256) + pb::bytes(2, std::string("R\x04\x03\x02\x01\x02", 6)))));
      auto receipt = [&](uint32_t to, const std::string& b) { std::string r = pb::bytes(1, pb::fixed(1, 0x80000005) + pb::fixed(2, to) + pb::bytes(4, pb::num(1, 256) + pb::bytes(2, b))); return l.receive(reinterpret_cast<const uint8_t*>(r.data()), r.size()); };
      uint32_t n = 0; std::string ok("R\x04\x03\x02\x01", 5);
      CHECK(receipt(0x80000005, ok) && l.takeReceipt(n) && n == 0x01020304 && !l.takeReceipt(n) && !l.takeAnswer(g));
      CHECK(!receipt(7, ok) && !receipt(0x80000005, "R12") && !receipt(0x80000005, "") && !l.takeReceipt(n)); }
    { CHECK(pinWait(0) == 15000 && pinWait(4) == 15000 && pinWait(5) == 30000 && pinWait(40) == 3840000 && pinWait(4000000000u) == 3840000); }
    { CHECK(goodSource("http://192.168.1.20:8000/cyd-latest.cydfw") && goodSource("http://a"));
      for (const char* bad : {"", "http://", "http:///x", "https://a/b", "ftp://a", "http://a b", "http://a\nHost: x", "a"}) CHECK(!goodSource(bad));
      CHECK(!goodSource("http://" + std::string(200, 'a')) && versionText(versionCode("0.6.0")) == "0.6.0" && versionText(versionCode("1.12.3")) == "1.12.3"); }
    { uint8_t secret[64], open[32], seed[32] = {7}, other[32] = {9}; crypto_eddsa_key_pair(secret, open, seed);
      std::string image(5000, 'x'); uint8_t head[kFirmwareHead]; memcpy(head, kFirmwareMagic, 8);
      uint32_t n[2] = {versionCode("0.5.0"), uint32_t(image.size())}; for (int i = 0; i < 8; i++) head[8 + i] = uint8_t(n[i / 4] >> (i % 4 * 8));
      crypto_blake2b_ctx h; crypto_blake2b_init(&h, 64); crypto_blake2b_update(&h, reinterpret_cast<const uint8_t*>(image.data()), image.size());
      uint8_t m[80]; firmwareMessage(m, head, &h); crypto_eddsa_sign(head + 16, secret, m, sizeof m);
      const std::string file = std::string(reinterpret_cast<char*>(head), sizeof head) + image;
      using R = FirmwareReader; std::string written;
      auto run = [&](std::string f, const uint8_t* key, const char* now, size_t step) {
          R r(key, versionCode(now)); R::Result last = R::More; written.clear();
          for (size_t at = 0; at < f.size(); at += step) last = r.feed(reinterpret_cast<const uint8_t*>(f.data()) + at, std::min(step, f.size() - at), [&](const uint8_t* d, size_t s) { written.append(reinterpret_cast<const char*>(d), s); });
          return last; };
      for (size_t step : {size_t(1), size_t(79), size_t(80), size_t(81), size_t(1436), file.size()}) CHECK(run(file, open, "0.4.9", step) == R::Ready && written == image);
      CHECK(run(file, open, "0.5.0", 1436) == R::Ready && run(file, open, "0.5.1", 1436) == R::Older && written.empty() && run(file, open, "1.0.0", 7) == R::Older);
      CHECK(run(file, other, "0.4.0", 1436) == R::Forged);
      for (size_t at : {size_t(9), size_t(16), size_t(79), size_t(80), file.size() - 1}) { std::string bad = file; bad[at] ^= 1; CHECK(run(bad, open, "0.4.0", 1436) != R::Ready); }
      CHECK(run(file.substr(0, file.size() - 1), open, "0.4.0", 1436) == R::More && run(file + "x", open, "0.4.0", 1436) == R::NotFirmware && run(image, open, "0.4.0", 1436) == R::NotFirmware);
      { std::string c5 = file; memcpy(&c5[0], kMarkC5, 8); CHECK(run(c5, open, "0.4.0", 1436) == R::NotFirmware && written.empty() && !firmwareVersion(reinterpret_cast<const uint8_t*>(c5.data())));
        std::string esp(2000, 0); esp[0] = char(0xE9); CHECK(markFor(esp) == kMark40); esp[12] = 23; CHECK(markFor(esp) == kMarkC5);
        esp[12] = 9; CHECK(!markFor(esp)); esp[12] = 0; esp[13] = 1; CHECK(!markFor(esp) && !markFor(std::string(2000, 0)) && !markFor("x")); }
      CHECK(versionCode("0.4.1") < versionCode("0.5.0") && versionCode("0.10.0") > versionCode("0.9.9") && versionCode("1.0.0") > versionCode("0.99.99")); }
    puts("protocol: all checks passed");
}

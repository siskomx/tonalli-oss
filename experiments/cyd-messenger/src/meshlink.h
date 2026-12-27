// SPDX-License-Identifier: GPL-3.0-or-later
// The small part of Meshtastic's client protocol that Tonalli Chat uses (configuration, node names and
// broadcast text), so Tonalli can use this board like one of its radios. Written from the public protobuf
// definitions; this is not Meshtastic firmware and cannot talk to LoRa radios. No Arduino code here.
#pragma once
#include <deque>
#include "protocol.h"

namespace cyd {
namespace pb {  // protobuf encoding
inline std::string varint(uint32_t v) { std::string s; while (v > 127) { s += char(v | 0x80); v >>= 7; } return s += char(v); }
inline std::string num(uint32_t field, uint32_t v) { return varint(field << 3) + varint(v); }
inline std::string fixed(uint32_t field, uint32_t v) { uint8_t b[4]; put32(b, v); return varint(field << 3 | 5) + std::string(reinterpret_cast<char*>(b), 4); }
inline std::string bytes(uint32_t field, const std::string& v) { return varint(field << 3 | 2) + varint(uint32_t(v.size())) + v; }

struct Reader {  // rejects anything malformed by returning false from next()
    const uint8_t* p; const uint8_t* end; uint32_t field = 0, wire = 0; uint64_t value = 0; const uint8_t* data = nullptr; size_t size = 0;
    Reader(const uint8_t* begin, size_t n) : p(begin), end(begin + n) {}
    bool read(uint64_t& v) {
        v = 0;
        for (int shift = 0; shift < 64 && p < end; shift += 7) { uint8_t b = *p++; v |= uint64_t(b & 0x7F) << shift; if (!(b & 0x80)) return true; }
        return false;
    }
    bool next() {
        uint64_t key; if (p >= end || !read(key)) return false;
        field = uint32_t(key >> 3); wire = uint32_t(key & 7);
        if (wire == 0) return read(value);
        if (wire == 5 || wire == 1) { size_t n = wire == 5 ? 4 : 8; if (size_t(end - p) < n) return false; value = get32(p); p += n; return true; }
        if (wire != 2) return false;
        uint64_t n; if (!read(n) || n > uint64_t(end - p)) return false;
        data = p; size = size_t(n); p += size; return true;
    }
};
}  // namespace pb

class MeshLink {
public:
    static constexpr size_t kMaxFrames = 40;
    static constexpr uint32_t kPrivatePort = 256;
    // `self` is the link's own node. The person at this board is a different node, because Tonalli
    // hides messages that come from the radio itself.
    MeshLink(uint32_t self, std::string firmware) : self_(self), firmware_(std::move(firmware)) {}
    void setSelf(uint32_t self, const std::string& wifiKey) { self_ = self; wifiKey_ = wifiKey; }
    bool active() const { return active_; }
    void reset() { active_ = false; frames_.clear(); texts_.clear(); answers_.clear(); receipts_.clear(); }

    // One ToRadio message from Tonalli. False if it makes no sense.
    bool receive(const uint8_t* data, size_t size) {
        pb::Reader r(data, size); bool known = false;
        while (r.next()) {
            if (r.field == 3 && r.wire == 0) { configure(uint32_t(r.value)); known = true; }
            else if (r.field == 4 && r.wire == 0) { reset(); return true; }
            else if (r.field == 7) known = true;  // heartbeat
            else if (r.field == 1 && r.wire == 2) known |= packet(r.data, r.size);
        }
        return known;
    }
    bool next(std::string& frame) { return pop(frames_, frame); }
    // Questions for Tonalli use Meshtastic's private application port, which its radios do not interpret.
    // Question: kind ('A' for AI, 'B' for books) and text. Answer: the same kind, then '+' for more to come,
    // '.' for the end or '!' for a reason it was not answered, and text.
    void pushQuestion(uint32_t from, uint32_t id, char kind, const std::string& text) {
        if (active_) push(pb::bytes(2, pb::fixed(1, from) + pb::fixed(2, self_) + pb::bytes(4, pb::num(1, kPrivatePort) + pb::bytes(2, kind + text)) + pb::fixed(6, id)));
    }
    bool takeAnswer(std::string& part) { return pop(answers_, part); }
    // Receipts, on the same port: 'R', the packet number, and from this board also how many more boards confirmed it.
    void pushReceipt(uint32_t from, uint32_t packet, int boards) {
        uint8_t b[5]; put32(b, packet); b[4] = uint8_t(boards);
        if (active_) push(pb::bytes(2, pb::fixed(1, from) + pb::fixed(2, self_) + pb::bytes(4, pb::num(1, kPrivatePort) + pb::bytes(2, "R" + std::string(reinterpret_cast<char*>(b), 5)))));
    }
    bool takeReceipt(uint32_t& packet) { if (receipts_.empty()) return false; packet = receipts_.front(); receipts_.pop_front(); return true; }
    struct Text { std::string text; uint32_t packet; };
    bool takeText(Text& out) { if (texts_.empty()) return false; out = std::move(texts_.front()); texts_.pop_front(); return true; }

    void addNode(uint32_t id, const std::string& name) {
        if (nodes_[id] == name) return;
        nodes_[id] = name;
        if (active_) push(pb::bytes(4, node(id, name)));
    }
    void pushText(uint32_t from, uint32_t id, const std::string& text) {
        if (active_) push(pb::bytes(2, pb::fixed(1, from) + pb::fixed(2, 0xFFFFFFFF) + pb::bytes(4, pb::num(1, 1) + pb::bytes(2, text)) + pb::fixed(6, id)));
    }

private:
    static bool pop(std::deque<std::string>& q, std::string& out) { if (q.empty()) return false; out = std::move(q.front()); q.pop_front(); return true; }
    void push(std::string frame) { if (frames_.size() >= kMaxFrames) frames_.pop_front(); frames_.push_back(std::move(frame)); }
    static std::string node(uint32_t id, const std::string& name) {
        char hex[12]; snprintf(hex, sizeof hex, "!%08x", unsigned(id));
        return pb::num(1, id) + pb::bytes(2, pb::bytes(1, hex) + pb::bytes(2, name) + pb::bytes(3, clip(name, 4)));
    }
    void configure(uint32_t nonce) {
        frames_.clear(); active_ = true;
        push(pb::bytes(3, pb::num(1, self_)));                                      // MyNodeInfo
        push(pb::bytes(13, pb::bytes(1, firmware_)));                               // DeviceMetadata
        push(pb::bytes(4, node(self_, "CYD link")));
        size_t sent = 0;  // the newest frames must include all of this, so keep it well under kMaxFrames
        for (auto& n : nodes_) if (sent++ < 32) push(pb::bytes(4, node(n.first, n.second)));
        push(pb::bytes(10, pb::num(1, 0) + pb::bytes(2, pb::bytes(2, wifiKey_) + pb::bytes(3, "CYD")) + pb::num(3, 1)));  // primary channel; its key opens lanlink.h
        push(pb::num(7, nonce));                                                    // config_complete_id
    }
    bool packet(const uint8_t* data, size_t size) {
        pb::Reader r(data, size); uint32_t to = 0, id = 0; std::string text; bool isText = false, isAnswer = false;
        while (r.next()) {
            if (r.field == 2 && r.wire == 5) to = uint32_t(r.value);
            if (r.field == 6 && r.wire == 5) id = uint32_t(r.value);
            if (r.field == 4 && r.wire == 2) {
                pb::Reader d(r.data, r.size);
                while (d.next()) { if (d.field == 1 && d.wire == 0) { isText = d.value == 1; isAnswer = d.value == kPrivatePort; } if (d.field == 2 && d.wire == 2) text.assign(reinterpret_cast<const char*>(d.data), d.size); }
            }
        }
        if (isAnswer && to == self_ && text.size() == 5 && text[0] == 'R' && receipts_.size() < 16) { receipts_.push_back(get32(reinterpret_cast<const uint8_t*>(text.data()) + 1)); return true; }
        if (isAnswer && to == self_ && (text[0] == 'A' || text[0] == 'B') && text.size() >= 2 && text.size() <= 240 && answers_.size() < 8) { answers_.push_back(text); return true; }
        text = oneLine(text);
        if (to != 0xFFFFFFFF || !isText || text.empty() || text.size() > kMaxText || !cleanText(text) || texts_.size() >= 8) return false;
        texts_.push_back({text, id});
        return true;
    }
    uint32_t self_; std::string firmware_, wifiKey_; bool active_ = false;
    std::deque<std::string> frames_, answers_; std::deque<Text> texts_; std::deque<uint32_t> receipts_; std::map<uint32_t, std::string> nodes_;
};

// USB: each protobuf is preceded by 0x94 0xC3 and a big-endian length.
struct SerialFrames {
    std::string frame;
    static std::string wrap(const std::string& f) { return std::string("\x94\xC3", 2) + char(f.size() >> 8) + char(f.size() & 255) + f; }
    bool feed(uint8_t b) {
        if (at_ == 0) { at_ = b == 0x94; return false; }
        if (at_ == 1) { at_ = b == 0xC3 ? 2 : b == 0x94; return false; }
        if (at_ == 2) { want_ = size_t(b) << 8; at_ = 3; return false; }
        if (at_ == 3) { want_ |= b; frame.clear(); at_ = want_ && want_ <= 512 ? 4 : 0; return false; }
        frame += char(b);
        if (frame.size() < want_) return false;
        at_ = 0; return true;
    }
private:
    int at_ = 0; size_t want_ = 0;
};
}  // namespace cyd
